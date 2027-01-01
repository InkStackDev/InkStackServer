# GitHub 第三方登录实现

## 整体结构

整个功能很内聚，只有四个部分：**三个接口、一个绑定管理器、一张绑定表**。

- **入口接口** `/api/v1/auth/oauth/github`：负责把用户送到 GitHub 授权页。
- **回调接口** `/api/v1/auth/oauth/github/callback`：负责换 token、拉用户、建立本地登录态。
- **绑定入口** `/api/v1/auth/oauth/github/bind`：已登录用户把自己的 GitHub 账户绑定到当前账号，复用同一个回调。
- **绑定管理器**：负责第三方身份与本地账号的映射查询和写入。
- **绑定表**：记录 `provider + open_id → user_id` 的对应关系。

登录入口与回调是**免登录**的公开接口——因为回调必须发生在本地会话建立之前，这是必然的。绑定入口要求已登录。

## 一、配置

一共四项配置，通过环境变量注入：

| 配置 | 作用 |
|------|------|
| `client_id` | 拼授权 URL、换 token |
| `client_secret` | 只在服务端换 token 时使用 |
| `callback_url` | 授权和换 token 都要带，两边必须完全一致 |
| `frontend_base` | 登录完成后跳回前端的基址 |

配置走的是模板 + 环境变量替换的流程：YAML 模板里放占位符，部署时根据 dev / prod 环境注入真实值，脚本做替换，占位符没被替换会直接失败。生产环境的 `client_secret` 由 CI 从仓库密钥注入，不落代码库。

开发环境的 `callback_url` 指向本地前端端口，由前端开发服务器把 `/api` 同源代理到后端，这样回调地址和线上保持一致，不需要为本地单独注册。

## 二、登录流程

### 第一段：入口

1. 用户点击"用 GitHub 登录"，请求入口接口，可以带一个登录后要跳回的前端路径。
2. 这个跳转路径会做**规范化和白名单校验**：只接受站内的相对路径，协议相对地址（`//` 开头）一律拒绝，非法值回退到默认首页——这是一道开放重定向防护。
3. 生成一个随机 `state`，把它和跳转路径一起写进 Redis，**设置 10 分钟过期**。注意 Redis 里存的是跳转目标，不是用户身份。
4. 拼出 GitHub 授权地址，带上 `client_id`、`callback_url`、最小 scope（`read:user user:email`）和 `state`，然后 302 跳过去。

### 第二段：回调

1. GitHub 带着 `code` 和 `state` 回调回来。
2. **校验并消费 state**：从 Redis 取出对应记录，取到后**立刻删除**。取不到就是无效、过期或重放，直接失败。删除动作保证了 state 只能被消费一次。
3. 用 `code` 向 GitHub 换 `access_token`，请求带 `Accept: application/json`，只认返回里非空的 token。
4. 拿 token 拉用户资料：先取 GitHub 的数字 `id`（作为后续唯一标识）、`login`、`name`、`email`、`avatar`；如果 `email` 为空，再单独拉一次邮箱列表，优先取"主邮箱且已验证"的那条。
5. 所有对 GitHub 的请求统一走一个带重试的封装：最多三次、30 秒超时，**只在连接失败/超时时退避重试**，业务解析失败不重试。

### 第三段：账号解析

按顺序尝试，命中即止：

1. **已有绑定**：用 `(provider=github, open_id)` 查绑定表，找到就取对应的本地用户。
2. **邮箱自动关联**：没有绑定但 GitHub 返回了邮箱时，用邮箱找本地已有账号，找到就把 GitHub 身份绑上去。
3. **创建新用户**：都没有就新建。
   - 邮箱缺失时用一个 GitHub 专用占位邮箱兜底，建号前再查一次防止重复。
   - 账号名优先用 GitHub `login`，冲突或非法时回退到 `gh_<id>` 并加后缀去重；显示名同理。
   - 头像、GitHub 主页链接一并写入。
   - **密码字段塞一个随机不可用的哈希**，保证这个账号永远无法用密码登录，避免意外。
   - 角色默认普通用户，状态为激活。
4. 最后做一次兜底校验：用户必须存在、状态激活、未被删除，否则拒绝。

### 第四段：建立本地登录态

这一段复用统一的 `AuthService::IssueSession`，与普通密码登录、2FA 登录完全一致：

1. 从系统设置读空闲会话时长（默认 24 小时），生成随机 `SESSIONID`。
2. 在 Redis 中写入服务端会话（用户、IP、User-Agent、创建/活跃时间）。
3. 设置 `SESSIONID` Cookie：`HttpOnly`、`SameSite=Lax`，生产环境带 `Secure`。
4. 更新用户最近登录时间。
5. OAuth 登录跳过两步验证，直接签发会话。

### 第五段：最终跳转

全部成功后，跳回 `frontend_base` 加上之前存的跳转路径，并带上成功标记；失败则跳到前端错误页，用错误码作为参数让前端展示。

## 二点五、已登录用户绑定 GitHub

登录之外，已有账号还可以主动绑定 GitHub：

1. 调用 `GET /api/v1/auth/oauth/github/bind?redirect=<站内路径>`。这是登录后才能访问的接口，未登录返回
   `1101`。`redirect` 仍按登录入口的规则做正则化和站内白名单校验，默认 `/index`。
2. 接口生成随机 state，写入 Redis 时记录的是 `bind:<当前用户 ID>:<redirect>`，有效期与登录 state 相同
   （600 秒），随后 302 到同一个 GitHub 授权地址。state 里的 `:` 不属于合法回跳路径字符，因此不会和普通登录
   state 混淆。
3. GitHub 回调仍是 `/api/v1/auth/oauth/github/callback`。回调先消费 state，若读到 `bind:` 前缀就走绑定流程：
   校验目标用户存在、状态正常，检查该 GitHub 身份和当前用户已有的绑定，然后写入绑定表。这一步**不创建用户、
   不签发新会话**，完成后仍停留在原登录态。
4. 绑定规则：同一 GitHub 身份已绑在当前用户下时幂等成功；同一 GitHub 身份已属于其他用户返回 `2040`；当前
   用户已绑定另一个 GitHub 身份返回 `2041`；写入失败返回 `2042`。任意时刻一个用户只保留一个 GitHub 绑定。
5. 绑定成功跳回 `frontend_base + redirect`，并追加 `github_bind=1`；失败也跳回原页面，追加
   `github_bind_error=<错误码>`。state 缺失或无法解析时无法得知原回跳页面，仍跳转到
   `/auth?oauth_error=2028`。

绑定复用登录的 `user_oauth` 表和授权配置；`UserOAuthService::GetByUser` 用于按本地用户查现有绑定。

### 绑定状态与解绑

用户信息接口 `GET /api/v1/users/me` 新增两个字段（仅本人或管理员可见，其他用户的资料响应不返回绑定信息）：

```json
{
    "github_bound": true,
    "github_login": "octocat"
}
```

- 未绑定时 `github_bound` 为 `false`，`github_login` 为空字符串。
- 绑定或解绑后下一次读取立即生效，状态来自 `user_oauth` 表，不依赖前端本地状态。
- 前端可据此把入口显示成“已绑定 octocat”，并展示解绑按钮。

解除绑定接口：

```http
DELETE /api/v1/auth/oauth/github/bind
```

- 需要登录，未登录返回 `1101`。
- 成功返回 `{ "github_bound": false, "github_login": "" }`。
- 重复调用幂等：当前用户未绑定时也返回成功。
- 解绑只删除 `user_oauth` 中的 GitHub 绑定，不删除本地账号，也不会主动注销当前会话。
- 解绑后请确认账号仍能通过密码、Passkey 或其他已配置方式登录；仅有 GitHub 一种登录方式的账号需要先设置其他登录方式。

资料响应中的 `github` 字段与绑定关系保持一致：已绑定时为
`https://github.com/{github_login}`，未绑定时为空字符串。该字段由后端根据
`user_oauth` 计算，不读取用户资料表中的旧 `github` 字段。

资料更新接口 `PATCH /api/v1/users/me` 不再接受 `github` 写入字段。前端应通过
GitHub 绑定/解绑接口修改这一状态；调用资料更新接口时附带 `github` 会被忽略，
如果请求只有 `github` 而没有其他可更新字段，会返回缺少参数的 `USER_NO_PARAM`。

## 三、数据模型

| 表                | 存什么                                                            |
|-------------------|-------------------------------------------------------------------|
| 用户表            | 本地账号主体，账号/昵称/邮箱唯一，含头像、GitHub 链接、角色状态等 |
| 绑定表            | `provider + open_id` 唯一，记录第三方身份与本地用户的映射和登录名 |
| 会话存储（Redis） | 会话 ID 哈希、用户 ID、IP、User-Agent、创建/活跃/过期时间         |

有一点值得强调： **GitHub 的 access_token 全程不落库**，只在回调请求内临时使用，用完即弃，也不做刷新令牌存储。长期保存的是
**我们自己站点**的服务端会话，不是 GitHub 的 token。

## 四、后续请求如何鉴权

我们 **没有用 JWT**，而是"服务端会话 + HttpOnly Cookie"：

1. 登录成功后 `AuthService` 生成随机 `SESSIONID`，写入 Redis 会话，并下发带 `HttpOnly` / `SameSite` 的 Cookie。
2. 每个请求进来时，框架从 `SESSIONID` 解析会话、校验用户状态，并把登录上下文交给业务 servlet。
3. 需要登录的接口由 `BlogLoginedServlet` 统一拦截；管理员接口再由 `BlogAdminServlet` 校验角色。
4. 登出、改密、封禁、删除账号都会删除服务端会话并清理 Cookie。

认证只接受 `SESSIONID` Cookie，不再兼容旧的 `S_UID` / `S_TOKEN` Cookie 或旧 token query。

## 五、错误码

GitHub 专属错误码：

- **GitHub OAuth 失败（2027）**：未配置、换 token 失败、拉资料失败，或绑定流程写入 state 失败。
- **state 无效（2028）**：`state` 缺失、过期或重放。
- **该 GitHub 账户已绑定其他用户（2040）**。
- **当前账户已绑定其他 GitHub 账户（2041）**。
- **绑定 GitHub 账户失败（2042）**。

其余复用通用错误码（用户不存在、账号异常、数据库操作失败）。登录回调失败以 `oauth_error` 参数带给前端；
能识别为绑定流程的失败以 `github_bind_error` 参数带回发起绑定的页面。

## 小结

一句话概括这套实现的设计取舍：

- **最小权限 + state 一次性消费 + 跳转白名单** 三道安全防线；
- **GitHub token 即用即弃**，登录态完全自建，与 GitHub 解耦；
- **绑定 → 邮箱关联 → 新建** 三级账号解析，兼顾老用户和自动关联；
- **复用密码登录的会话体系**，只额外跳过 2FA，保持鉴权逻辑单一。
