# Mock 界面后端接入规划

> 状态：**待确认，尚未修改代码**
>
> 范围：`BookmarksTab` / `MediaManagement` / `ProductList` / `SubscribeBox` 四个仍在使用本地 mock 的界面。
>
> 目标：按现有后端分层补齐接口，不引入新的运行时依赖；先做 P0（收藏、稍后读、订阅、媒体库），P1（产品包）最后做。

---

## 0. 结论摘要

| 模块          | 落地方式                                                                | 优先级 | 预估      |
|---------------|-------------------------------------------------------------------------|--------|-----------|
| 收藏 / 稍后读 | 新增 `bookmark_folder` / `bookmark` / `read_later` 三张表 + 8 个接口    | P0     | 2～2.5 天 |
| 邮件订阅      | 新增 `subscription` 表 + 3 个接口 + 2 个邮件模板                        | P0     | 1～1.5 天 |
| 媒体库        | 新增 `media_folder` / `media_file` 两张表 + 6 个接口；上传/登记本轮不做 | P0     | 2～2.5 天 |
| 产品包        | 静态配置或 `product` 表 + 1 个公开接口                                  | P1     | 0.5 天    |
| 公共改造      | 分页 helper、错误码、i18n、DBManager 注册                               | P0     | 0.5 天    |

总计约 **7～9 个开发日**，不包含 Linux 侧联调和前端改造。

---

## 1. 现状核对（会影响接口契约的事实）

### 1.1 响应包裹不是 `code/message`

仓库里所有 servlet 最终走 `Result::toJsonString()`（`src/Blog/SessionData.cc`），实际返回是：

```json
{ "errno": 0, "msg": "ok", "used": 1.23, "data": { } }
```

而这份接口清单写的是 `{ "code": 0, "message": "ok", "data": ... }`。

- 现有 210 条路由、前端已有的请求封装、`docs/*.md` 全部按 `errno/msg` 工作。
- **建议新接口继续用 `errno/msg`**，由前端 service 层做 `errno -> code` 映射；不建议为了这 4 个界面改全局响应包裹（会破坏所有已有接口）。
- 如果前端 mock service 已经写死 `code/message`，需要在联调前明确由哪一侧适配。

### 1.2 分页参数不统一

现有接口混用 `page_num/page_size`、`offset/size`、`page_from/page_size`，且没有 `has_more`。新接口按清单使用 `page`（从 1
开始）/ `size`，并统一补 `has_more`；**旧接口不动**。

### 1.3 文章表没有 `summary` / `cover`

`article` 表字段为
`id,user_id,title,content,type,state,channel,is_deleted,publish_time,views,praise,favorites,create_time,update_time`。

- 列表 `summary` 沿用现有约定：`content.substr(0, 100)`（见 `src/Blog/Service/ArticleQueryService.cc` 的 `FillListItem`）。
- `cover` 没有来源，第一版固定返回 `""`，前端按无封面处理。
- `category` 取文章的第一个分类；`tags` 取全部标签名。两者都是多对多表，需要额外查询。

### 1.4 收藏计数的历史遗产

`ArticleCounterService` 里仍有 `IncFavorites/DecFavorites`，维护：

- MySQL `article.favorites`
- Redis `fav_a2u:{article_id}`、`fav_u2a:{user_id}`
- 推荐服务的「已收藏过滤」索引

但当前没有任何写入口，且 `IncFavorites` 里把 Redis 命令写成了 `hexist`（正确是 `hexists`），见
`src/Blog/Service/ArticleCounterService.cc:147`。如果收藏接口要同步文章收藏数，需要顺手修掉这个 typo。

### 1.5 媒体库没有上传/登记来源

仓库里没有 `/upload/*`、分片上传、`UploadServlet`，也没有外部文件服务的客户端。清单里说的「复用现有文件服务」在本仓库不存在。

现有 `resource` 表（`dbproxy/xml/resource.xml`）是作业/文章等业务共用的底层文件元数据，带 `biz_type/biz_id`，
`FileDownloadServlet` 依赖它做下载。媒体库可以直接复用它的物理文件，但不应把管理后台的展示字段（alt、tags、缩略图、尺寸、下载数、公开状态）都塞进
`resource`。

### 1.6 订阅缺两样东西

- 邮件能力已有：`MailClient` + system_settings 里的 SMTP 配置 + `EventBus` 异步发信模式（参考
  `src/Blog/Servlets/Auth/UserSendCodeServlet.cc`）。
- 但没有「站点公网地址」配置。确认/退订链接必须拼出一个绝对 URL，`bin/conf/TechHaven.yml` 里目前只有
  `oauth.github.frontend_base`（前端站点根地址），没有通用 `site.public_base_url`。

### 1.7 管理员权限码与清单不一致

`BlogAdminServlet` 在非管理员时返回 `ACCESS_DENIED = 1102`；清单写的是 `1103`。但 1103 在本项目是 `ACCOUNT_INVALID`
（账号状态异常），不能混用。

**建议保持 1102**，前端把 1102 当无权限处理；不要为了对齐文档改全局管理员基类。

### 1.8 其它

- 日期：ORM 的 `datetime` 直接映射成秒级 `int64`（如 `article.publish_time`），与清单「秒级时间戳」一致；清单示例里的
  `"2026-07-10"` 只是 mock 字符串。建议 `date` 字段直接返回秒级时间戳，由前端格式化。
- ID：现有接口有的返回数字（文章详情），有的返回字符串（管理后台列表）。新接口按清单返回数字 `int64`。
- 收藏夹：初版 UI 只有「全部收藏」，因此第一轮只返回虚拟夹 `id=0` 和已有真实夹。后续已补收藏夹创建/重命名/删除接口（见
  3.1.1），前端可接。

---

## 2. 数据模型

所有表通过 `dbproxy/xml/*.xml` 定义，执行 `make orm` 生成 `dbproxy/data/DB/*`，并在 `src/Blog/DB/DBManager.cc` 的
`CreateAllTables()` / `MigrateAllTables()` 两处列表里注册。

### 2.1 `bookmark_folder`

| 字段          | 类型           | 说明         |
|---------------|----------------|--------------|
| `id`          | bigint PK auto |              |
| `user_id`     | bigint         | 所属用户     |
| `name`        | varchar(64)    | 夹名         |
| `sort`        | int            | 排序，默认 0 |
| `create_time` | datetime       |              |
| `update_time` | datetime       |              |

索引：`UNIQUE(user_id, name)`、`INDEX(user_id, sort)`。

> `id=0` 的「全部收藏」是虚拟夹，不落库；真实夹本轮没有创建入口，表先建好。

### 2.2 `bookmark`

| 字段          | 类型           | 说明                               |
|---------------|----------------|------------------------------------|
| `id`          | bigint PK auto |                                    |
| `user_id`     | bigint         |                                    |
| `article_id`  | bigint         |                                    |
| `folder_id`   | bigint         | 0 表示未归类，只出现在「全部收藏」 |
| `create_time` | datetime       | 即 `bookmarked_at`                 |

索引：`UNIQUE(user_id, article_id, folder_id)`、`INDEX(user_id, folder_id, create_time)`、`INDEX(article_id)`。

- 同一篇文章可以同时存在于多个真实收藏夹，所以是「用户 × 文章 × 夹」唯一。
- 移除是物理删除：收藏关系没有独立生命周期，重新收藏就重新记录时间；避免软删 + 唯一索引的复活冲突。

### 2.3 `read_later`

| 字段          | 类型           | 说明            |
|---------------|----------------|-----------------|
| `id`          | bigint PK auto |                 |
| `user_id`     | bigint         |                 |
| `article_id`  | bigint         |                 |
| `is_read`     | tinyint        | 0 未读 / 1 已读 |
| `create_time` | datetime       | 即 `added_at`   |
| `update_time` | datetime       |                 |

索引：`UNIQUE(user_id, article_id)`、`INDEX(user_id, is_read, create_time)`。

同样物理删除。

### 2.4 `subscription`

| 字段                  | 类型           | 说明                                      |
|-----------------------|----------------|-------------------------------------------|
| `id`                  | bigint PK auto |                                           |
| `email`               | varchar(255)   | 唯一                                      |
| `status`              | tinyint        | 1 pending / 2 subscribed / 3 unsubscribed |
| `source`              | varchar(32)    | article / home / footer / unknown         |
| `confirm_token`       | varchar(64)    | 确认 token，确认后清空                    |
| `confirm_expire_time` | datetime       | 确认 token 过期时间                       |
| `unsubscribe_token`   | varchar(64)    | 退订 token，长期有效                      |
| `confirmed_at`        | datetime       | 可空，0 表示未确认                        |
| `unsubscribed_at`     | datetime       | 可空                                      |
| `create_time`         | datetime       |                                           |
| `update_time`         | datetime       |                                           |

索引：`UNIQUE(email)`、`INDEX(confirm_token)`、`INDEX(unsubscribe_token)`。

### 2.5 `media_folder`

| 字段          | 类型           | 说明                        |
|---------------|----------------|-----------------------------|
| `id`          | bigint PK auto |                             |
| `name`        | varchar(128)   | 显示名                      |
| `path`        | varchar(512)   | 唯一，如 `/articles/images` |
| `parent_id`   | bigint         | 0 表示顶层                  |
| `sort`        | int            |                             |
| `is_deleted`  | tinyint        | 软删                        |
| `create_time` | datetime       |                             |
| `update_time` | datetime       |                             |

索引：`UNIQUE(path)`、`INDEX(parent_id)`。

### 2.6 `media_file`

| 字段            | 类型           | 说明                                                           |
|-----------------|----------------|----------------------------------------------------------------|
| `id`            | bigint PK auto |                                                                |
| `resource_id`   | bigint         | 可空，关联 `resource.id`；外部文件可为 0                       |
| `folder_id`     | bigint         | 0 表示未归类                                                   |
| `name`          | varchar(256)   | 展示名（不含扩展名）                                           |
| `original_name` | varchar(256)   | 原始文件名                                                     |
| `type`          | int32          | 1 image / 2 video / 3 document / 4 archive / 5 audio / 6 other |
| `mime_type`     | varchar(128)   |                                                                |
| `size`          | bigint         | 字节                                                           |
| `url`           | varchar(1024)  | 访问地址                                                       |
| `thumbnail_url` | varchar(1024)  | 可空                                                           |
| `width`         | int32          | 非图片为 0                                                     |
| `height`        | int32          | 非图片为 0                                                     |
| `duration`      | int32          | 音视频秒数，其它为 0                                           |
| `tags`          | varchar(512)   | 逗号分隔，如 `react,logo`                                      |
| `alt`           | varchar(255)   |                                                                |
| `description`   | varchar(1024)  |                                                                |
| `author_id`     | bigint         | 上传者                                                         |
| `downloads`     | bigint         | 下载数                                                         |
| `is_public`     | tinyint        | 默认 1                                                         |
| `is_deleted`    | tinyint        | 软删                                                           |
| `create_time`   | datetime       |                                                                |
| `update_time`   | datetime       |                                                                |

索引：`INDEX(resource_id)`、`INDEX(folder_id)`、`INDEX(type)`、`INDEX(author_id)`、`INDEX(create_time)`。

**为什么新建 `media_file` 而不是直接扩 `resource`：**

- `resource` 是作业、文章等多业务共用的底层表，加 10 个管理后台字段会污染所有业务。
- 媒体库删除应该是「从库中移除」，不应物理删除文件；软删 `media_file` 不影响文章里已经引用的图片。
- 外部文件服务只给 `file_id` 时，`media_file` 可以独立存在（`resource_id=0`），后续再补关联。

### 2.7 `product`（P1，可选）

如果产品包要做成可配置，再建：

`id, name, description, category, tech_stack, version, link, users, cover, sort, is_deleted, create_time, update_time`。

如果只是展示且没有后台维护入口，建议先放静态配置（见 5.4），不建表。

---

## 3. 接口设计

所有路径都在 `/api/v1` 下；响应包裹沿用 `errno/msg/data`。

### 3.1 收藏夹 / 收藏

| 方法   | 路径                                | 鉴权 | 说明                             |
|--------|-------------------------------------|------|----------------------------------|
| GET    | `/users/me/bookmark-folders`        | 登录 | 收藏夹列表（含虚拟夹 0）         |
| POST   | `/users/me/bookmark-folders`        | 登录 | 创建收藏夹                       |
| PATCH  | `/users/me/bookmark-folders/{id}`   | 登录 | 重命名收藏夹                     |
| DELETE | `/users/me/bookmark-folders/{id}`   | 登录 | 删除收藏夹，夹内收藏回到未归类   |
| GET    | `/users/me/bookmarks`               | 登录 | 夹内文章 / 全部收藏              |
| POST   | `/users/me/bookmarks`               | 登录 | **新增收藏（清单缺失，建议补）** |
| PATCH  | `/users/me/bookmarks/{article_id}`  | 登录 | 在收藏夹之间转移文章             |
| DELETE | `/users/me/bookmarks/{article_id}`  | 登录 | 移除收藏，`folder_id` 可选       |
| GET    | `/users/me/read-later`              | 登录 | 稍后读列表                       |
| POST   | `/users/me/read-later`              | 登录 | 加入稍后读                       |
| PATCH  | `/users/me/read-later/{article_id}` | 登录 | 标记已读/未读                    |
| DELETE | `/users/me/read-later/{article_id}` | 登录 | 移除稍后读                       |

#### 3.1.1 收藏夹列表

`GET /users/me/bookmark-folders`

```json
{
    "list": [
        { "id": 0, "name": "", "article_count": 4, "is_default": true },
        { "id": 31, "name": "前端进阶", "article_count": 2, "is_default": false }
    ]
}
```

- `id=0` 固定存在，`name` 返回空串，前端用 i18n 显示「全部收藏」；`is_default=true`。
- `article_count`：
    - 虚拟夹 0：该用户去重后的文章数（同一文章在多个夹只算一次）。
    - 真实夹：该夹内文章数。
- 真实夹按 `sort, id` 排序；没有真实夹时只返回 0。

#### 3.1.1a 创建 / 重命名 / 删除收藏夹

`POST /users/me/bookmark-folders`，body：

```json
{ "name": "前端进阶" }
```

`PATCH /users/me/bookmark-folders/{folder_id}`，body 同上。

成功返回：

```json
{ "id": 31, "name": "前端进阶", "article_count": 0, "is_default": false }
```

`DELETE /users/me/bookmark-folders/{folder_id}` 返回：

```json
{ "deleted": 1, "moved_bookmarks": 3 }
```

- 名称 trim 后 1–64 个字符，禁止控制字符；每用户最多 50 个收藏夹。
- 同一用户下名称唯一，重复返回 `13006`；名称为空/超长返回 `13008`；超过上限返回 `13007`。
- `folder_id=0` 是虚拟「全部收藏」，不能重命名或删除，传 0 返回 `1002`。
- 不属于当前用户的夹统一返回 `13001`，不区分「不存在」和「无权限」。
- 删除真实夹时，夹内收藏会移动到未归类（`folder_id=0`），不会从「全部收藏」消失；`moved_bookmarks` 为移动的记录数。
- 收藏夹列表接口只返回虚拟夹 `id=0` 和真实夹，不返回每篇文章归属的夹；文章详情如需显示「已收藏到哪些夹」，需另加字段或接口。

#### 3.1.1b 转移收藏

`PATCH /users/me/bookmarks/{article_id}`，body：

```json
{ "from_folder_id": 31, "to_folder_id": 32 }
```

- `from_folder_id` 是文章当前所在夹，`to_folder_id` 是目标夹；`0` 表示未归类（「全部收藏」下的散收藏）。
- 源记录必须存在，否则 `13005`；源/目标夹不属于当前用户返回 `13001`。
- 目标夹已有该文章时，只删除源记录，不产生重复行；`from_folder_id == to_folder_id` 时为空操作，`moved=0`。
- 成功返回：

```json
{ "article_id": 1001, "from_folder_id": 31, "folder_id": 32, "moved": 1 }
```

- 转移不改变文章 `favorites` 计数，保留原 `bookmarked_at` 时间。
- 这是“移动”不是“复制”：源夹中的记录会被删除；如果文章同时存在于多个夹，只会移动指定 `from_folder_id` 的那一条。

#### 3.1.2 夹内文章 / 全部收藏

`GET /users/me/bookmarks?folder_id=31&page=1&size=10`

- `folder_id` 省略或为 0：全部收藏，按文章去重；`bookmarked_at` 取该文章最近一次收藏时间。
- `folder_id>0`：只查该夹；必须校验夹属于当前用户，不属于则返回空列表（不暴露夹是否存在）。

返回字段：

```json
{
    "list": [{
        "id": 1001,
        "title": "用 React 19 的 Actions 重构表单提交链路",
        "summary": "从手写 loading/error 状态到 useActionState……",
        "author": "陈屿",
        "category": "前端",
        "tags": ["React", "TypeScript"],
        "cover": "",
        "date": 1764921600,
        "views": 1284,
        "likes": 96,
        "bookmarked_at": 1764921600
    }],
    "total": 4,
    "page": 1,
    "size": 10,
    "has_more": false
}
```

字段映射：

| 返回字段        | 来源                                                  |
|-----------------|-------------------------------------------------------|
| `id`            | `article.id`                                          |
| `title`         | `article.title`                                       |
| `summary`       | `article.content.substr(0, 100)`                      |
| `author`        | 作者 `user.name`                                      |
| `category`      | 第一个分类名；没有则为 `""`                           |
| `tags`          | 全部标签名数组                                        |
| `cover`         | 固定 `""`                                             |
| `date`          | `article.publish_time`（秒）                          |
| `views`         | `article.views`                                       |
| `likes`         | `article.praise`                                      |
| `bookmarked_at` | `bookmark.create_time`；全部收藏取 `MAX(create_time)` |

实现建议：在 `ArticleQueryService` 增加一个按 ID 批量取 `ListItem` 的公开方法，复用现有 `FillListItem`
的作者/分类查询，并顺带补标签，避免收藏列表重复写一套 N+1 逻辑。

#### 3.1.3 新增收藏（建议补）

`POST /users/me/bookmarks`

```json
{ "article_id": 1001, "folder_id": 31 }
```

- `folder_id` 可省略，默认 0（未归类）。
- 校验文章存在且未删除、已发布；`folder_id>0` 时校验夹属于当前用户，否则 `BOOKMARK_FOLDER_NOT_FOUND(13001)`。
- 幂等：已存在同一 `(user, article, folder)` 直接返回成功。
- 返回 `{ "is_bookmarked": true }`。
- **没有这个接口，收藏数据永远无法产生**，所以即使清单没列，也建议一起做。

#### 3.1.4 移除收藏

`DELETE /users/me/bookmarks/{article_id}?folder_id=31`

- 传 `folder_id>0`：只删该夹的那一行。
- 不传或传 0：删除该用户对该文章的所有收藏记录（所有夹）。
- 返回 `{ "removed": 1 }`，已不存在返回 `{ "removed": 0 }`（幂等）。

#### 3.1.5 收藏计数同步

在「该用户对这篇文章的收藏行数从 0 变 1」时调用 `ArticleCounterService::IncFavorites(article_id, "", uid)`；从 1 变 0 时调用
`DecFavorites`。

- 只在总数跨越 0/1 时调用，避免同一文章多夹重复加减。
- 需要先把 `ArticleCounterService.cc` 里的 `hexist` 改成 `hexists`。
- 计数更新是 best-effort：先提交收藏表，再更新计数；失败只记日志，不回滚收藏。
- 如果决定「收藏」和「文章收藏数」是两套概念，也可以不调；但这样文章详情的 `favorites` 会一直不变。**建议同步**。

#### 3.1.6 稍后读

`GET /users/me/read-later?page=1&size=10`

```json
{
    "list": [{
        "article_id": 1003,
        "title": "用 AI 做代码评审：我们踩过的坑",
        "summary": "……",
        "author": "苏晚",
        "category": "AI",
        "cover": "",
        "date": 1764921600,
        "views": 642,
        "added_at": 1764921600,
        "is_read": false
    }],
    "total": 3,
    "page": 1,
    "size": 10,
    "has_more": false
}
```

`POST /users/me/read-later`，body `{ "article_id": 1001 }`，返回 `{ "is_read_later": true }`；重复调用不报错，保留原
`is_read` 状态。

`PATCH /users/me/read-later/{article_id}`，body `{ "is_read": true }`，返回 `{ "article_id": 1003, "is_read": true }`
；记录不存在返回 `READ_LATER_NOT_FOUND(13003)`。

`DELETE /users/me/read-later/{article_id}`，返回 `{ "removed": 1 }`，不存在返回 0。

> `is_read` 是 JSON bool；现有 `checkGetParamAs<bool>` 没有使用先例，落地时优先直接解析 body 的 `Json::Value`，避免 bool
> 被当成字符串解析失败。

### 3.2 邮件订阅

| 方法 | 路径                                | 鉴权 | 说明     |
|------|-------------------------------------|------|----------|
| POST | `/subscriptions`                    | 公开 | 提交订阅 |
| GET  | `/subscriptions/confirm?token=`     | 公开 | 邮件确认 |
| GET  | `/subscriptions/unsubscribe?token=` | 公开 | 邮件退订 |

#### 3.2.1 提交订阅

`POST /subscriptions`

```json
{ "email": "reader@example.com", "source": "article" }
```

流程：

1. 校验 email（复用 `IsEmail`）、`source` 白名单（`article/home/footer`，缺省 `unknown`）。
2. Redis 限流：`SET sub:rate:{email} 1 NX EX 60`，命中已存在返回 `SUBSCRIPTION_TOO_FREQUENT(1429)`。
3. 查 `subscription.email`：
    - 不存在：插入 `status=pending`，生成 32 位 `confirm_token`（24 小时有效）和长期 `unsubscribe_token`。
    - `pending`：刷新 `confirm_token` 和过期时间，重发确认邮件。
    - `subscribed`：直接返回 `{ "status": "subscribed" }`，不发信。
    - `unsubscribed`：改回 `pending`，生成新 token 并重发确认邮件。
4. SMTP 未配置（`smtp_host` 为空或端口为 0）时返回 `SMTP_NOT_CONFIGURED(9008)`，不落 pending 记录（避免用户收不到信却显示待确认）。
5. 邮件通过 EventBus 异步发送；POST 只等待落库和事件投递，不等待 SMTP。

返回：

```json
{ "status": "pending" }
```

或 `subscribed`。

> 建议新增独立事件 `EVENT_TYPE_SUBSCRIPTION_MAIL`，不要复用 `EVENT_TYPE_USER_SEND_CODE`（语义和后续模板会分开）。事件处理器与现有
> `EventUserSendCode` 一样，只负责调 `MailClient::Send`。

#### 3.2.2 确认 / 退订

两个 GET 都是用户从邮件点进来的，返回一个极简 HTML 结果页（`Content-Type: text/html; charset=utf-8`），不返回 JSON：

- 确认成功：`Subscription confirmed` + 站点链接。
- token 无效/过期：提示链接无效，可重新订阅。
- 退订成功：`Unsubscribed`。

确认逻辑：`confirm_token` 匹配且未过期且 `status=pending` → `status=subscribed`、写 `confirmed_at`、清空 `confirm_token`。
退订逻辑：`unsubscribe_token` 匹配 → `status=unsubscribed`、写 `unsubscribed_at`。

> 如果前端希望统一走 JSON，也可以改成 302 跳转到前端结果页；但当前没有前端结果路由，先返回 HTML 最省事。

#### 3.2.3 链接基址

确认/退订链接必须绝对 URL。建议新增配置：

```yaml
site:
  public_base_url: http://localhost:5173
```

- 注册到 `src/Blog/Config/AppConfig.cc`（`site.public_base_url`），同步 `bin/conf/TechHaven.yml`、`TechHaven.yml.tpl`、
  `CONFIG.md`。
- 读取优先级：`site.public_base_url` → `oauth.github.frontend_base` → 请求 `Host` + `X-Forwarded-Proto`。
- 非 `http(s)://` 绝对地址（包括空值或 YAML 空值被读成的 `~`）会被跳过并继续回退；生产环境应在 `prod.env`
  设置 `PUBLIC_BASE_URL`。模板中该占位符必须带引号，避免空值被 YAML 解析成 null。
- 链接形如 `${base}/api/v1/subscriptions/confirm?token=...`，要求前端/网关把 `/api` 反代到后端（现有 OAuth 回调就是这个模式）。

### 3.3 媒体库

| 方法   | 路径                        | 鉴权   | 说明                       |
|--------|-----------------------------|--------|----------------------------|
| GET    | `/admin/media/folders`      | 管理员 | 文件夹及统计               |
| GET    | `/admin/media`              | 管理员 | 文件列表/筛选/分页         |
| DELETE | `/admin/media/{media_id}`   | 管理员 | 单条删除                   |
| DELETE | `/admin/media?ids=12,13,14` | 管理员 | 批量删除                   |
| PATCH  | `/admin/media/{media_id}`   | 管理员 | 编辑元信息                 |
| POST   | `/admin/media/records`      | 管理员 | 登记外部文件（本轮可延后） |

#### 3.3.1 文件夹列表

`GET /admin/media/folders`

```json
{
    "list": [{
        "id": 1,
        "name": "文章图片",
        "path": "/articles/images",
        "parent_id": null,
        "file_count": 45,
        "size": 15728640,
        "created_at": 1730426400
    }]
}
```

- `file_count/size` 用 `media_file` 按 `folder_id` 聚合，过滤 `is_deleted=0`；只统计直接归属该夹的文件，不含子夹。
- `parent_id=0` 返回 `null`。
- 不做分页，文件夹数量有限。

#### 3.3.2 文件列表

`GET /admin/media?search=&type=image&folder=/articles/images&tags=react&page=1&size=5`

- `search`：`LOCATE(?, CONCAT_WS(' ', name, original_name, alt, description)) > 0`。
- `type`：`image|video|audio|document|archive|other`，映射到 1～6；非法值返回 `PARAM_INVALID(1002)`。
- `folder`：按 `media_folder.path` 精确匹配；不存在返回空列表。
- `tags`：`FIND_IN_SET(?, tags)`，逗号分隔存储。
- 排序：`create_time DESC, id DESC`；`size` 上限 100。

返回字段按清单：
`id, name, original_name, type, mime_type, size, url, thumbnail_url, dimensions, duration, author, folder, tags, alt, description, created_at, updated_at, downloads, is_public`。

- `type` 数字转字符串。
- `dimensions`：`width/height` 都为 0 时返回 `null`，否则 `{width,height}`。
- `duration`：0 返回 `null`。
- `author`：`{id,name}`；`author_id=0` 或用户不存在时返回 `null`。
- `folder`：`media_folder.path`，未归类返回 `""`。
- `tags`：逗号串拆成数组。

#### 3.3.3 删除

- 单条：`DELETE /admin/media/{id}`，软删 `media_file.is_deleted=1`，返回 `{ "deleted": 1 }`；不存在返回
  `MEDIA_NOT_FOUND(15001)`。
- 批量：`DELETE /admin/media?ids=12,13,14`，最多 100 个；软删存在的记录，返回 `{ "deleted": 3 }`。
- **只软删库记录，不删物理文件**。这样文章封面/正文里已经引用的 URL 不会立刻 404，也给后续清理任务留出引用检查空间。
- 当前没有「文章引用媒体」的关系表，所以无法准确返回 `in_use_count`；第一版不返回，删除策略用软删兜底。

#### 3.3.4 编辑元信息

`PATCH /admin/media/{id}`

```json
{ "alt": "React Logo", "description": "...", "tags": ["react"], "is_public": false }
```

- 只接受 `name/alt/description/tags/is_public`，部分字段更新；`tags` 数组写成逗号串。
- 返回 `{ "updated": 1 }`。

#### 3.3.5 登记外部文件（本轮可延后）

`POST /admin/media/records`

```json
{ "file_id": "xxx", "folder": "/articles/images", "tags": ["react"] }
```

- 依赖外部文件服务：需要知道 `file_id` 如何换成 `url/size/mime_type/尺寸`，以及是否同时写 `resource`。
- 本仓库没有这个服务，**建议本轮不实现**，等文件服务契约确定后补；媒体库先通过已有数据/后台导入产生内容。
- 如果只是要一个空壳，可先接受 `file_id` 存到 `resource_id`（或新增 `external_id`），其余字段由请求体可选传入；但不建议在没有契约时先写死。

#### 3.3.6 上传

不做。等外部文件服务接入后，再复用其分片上传，上传成功回调 `POST /admin/media/records`。

### 3.4 产品包（P1）

`GET /products?category=&page=1&size=20`（公开）

返回清单里的字段：`id,name,description,category,tech_stack,version,link,users,cover,sort`。

实现二选一：

- **A. 静态配置（推荐先做）**：`bin/conf/products.json`，`ProductService` 读取后过滤/分页。没有 DB 迁移，也没有后台维护入口；内容改动走发布。
- **B. `product` 表**：适合后续要后台 CRUD；但当前没有产品管理界面，表会一直空着，需要额外 seed。

产品页目前只在 DEV 挂载，且没有真实产品数据，建议排最后，甚至可以等前端确定内容后再做。

---

## 4. 公共改造

### 4.1 分页 helper

新增 `src/Blog/Util/Pagination.hpp/.cc`：

```cpp
struct PageRequest {
    int64_t page = 1;
    int64_t size = 10;
    int64_t offset() const { return (page - 1) * size; }
};

bool ParsePageRequest(chen::http::HttpRequest::ptr request, Result::ptr result, PageRequest& page);
void FillPageData(Json::Value& data, int64_t total, const PageRequest& page);
```

- `page < 1` 归一到 1；`size` 限制 1～100，默认 10。
- `has_more = total > page * size`。
- 只给新接口用，旧接口不改。

### 4.2 错误码

在 `src/Common/ErrorCodes.hpp` 新增：

| 常量                           | 值    | 场景                           |
|--------------------------------|-------|--------------------------------|
| `BOOKMARK_FOLDER_NOT_FOUND`    | 13001 | 收藏夹不存在/不属于当前用户    |
| `BOOKMARK_FOLDER_NAME_EXISTS`  | 13006 | 收藏夹名称已存在               |
| `BOOKMARK_FOLDER_LIMIT`        | 13007 | 收藏夹数量超过 50 个           |
| `BOOKMARK_FOLDER_NAME_INVALID` | 13008 | 收藏夹名称为空/超长/含控制字符 |
| `READ_LATER_NOT_FOUND`         | 13003 | 稍后读记录不存在               |
| `SUBSCRIPTION_TOKEN_INVALID`   | 14001 | 确认/退订 token 无效或过期     |
| `SUBSCRIPTION_TOO_FREQUENT`    | 1429  | 订阅限流                       |
| `MEDIA_NOT_FOUND`              | 15001 | 媒体不存在                     |
| `MEDIA_FOLDER_NOT_FOUND`       | 15002 | 文件夹不存在                   |
| `MEDIA_INVALID_TYPE`           | 15004 | 非法媒体类型                   |

同步 `config/zh-CN.json`、`config/en-US.json` 的 `errors`。

> 1429 直接对齐清单里的限流码；13/14/15 段目前未被占用。

### 4.3 i18n 邮件文案

在 `config/zh-CN.json` 和 `config/en-US.json` 的 `messages` 增加：

- `email.subscription.subject`
- `email.subscription.greeting`
- `email.subscription.intro`
- `email.subscription.confirm`
- `email.subscription.ignore`
- `email.subscription.footer`

### 4.4 配置

新增 `site.public_base_url`（见 3.2.3），更新：

- `src/Blog/Config/AppConfig.hpp/.cc`
- `src/Blog/Config/README.md` 的 key 表
- `bin/conf/TechHaven.yml` / `bin/conf/TechHaven.yml.tpl`
- `CONFIG.md`

### 4.5 路由与注册

每个新 servlet：

1. `src/Blog/Servlets/.../XxxServlet.hpp/.cc`
2. `src/Blog/Servlets/Servlets.hpp` 加 include
3. `src/Blog/Logic/BlogMsgHttp.cc` 加 `XX(...)`
4. 新表加进 `src/Blog/DB/DBManager.cc` 的 Create/Migrate 列表

---

## 5. 实施顺序

1. **基础设施**：分页 helper、错误码、i18n、`site.public_base_url`、DBManager 空表注册。
2. **收藏 / 稍后读**：三张表 → Repository → Service → 8 个 servlet → 路由 → 修 `hexist`。
3. **订阅**：表 → Service → 3 个 servlet → 事件/邮件模板 → 限流。
4. **媒体库**：两张表 → Service（列表聚合、软删）→ 5 个 servlet → 路由。
5. **产品包（P1）**：静态配置或表 + 1 个接口。
6. **联调**：Linux 构建、curl 冒烟、前端字段映射。

---

## 6. 验证计划（本机是 macOS，按 AGENTS.md 不能编译）

在 Linux 开发机执行：

```bash
make deps
make apply
make orm
make build
```

需要确认：

1. `make orm` 生成 5～7 个新 Dao，`DBManager` 启动日志出现 `migrate database end`，表结构正确。
2. 收藏：
    - 未登录访问 `/users/me/bookmarks` 返回 1101。
    - 同一文章加入两个夹后，「全部收藏」只出现一次，`article_count` 去重正确。
    - 从夹 A 移除但仍在夹 B 时，`article.favorites` 不变；从所有夹移除后减 1。
    - 重复 POST 不产生重复行。
    - 分页 `has_more` 正确。
3. 稍后读：重复加入幂等；`is_read` 切换；删除后列表消失。
4. 订阅：
    - 1 分钟内重复提交同邮箱返回 1429。
    - `subscribed` 状态重复提交不发信。
    - 确认/退订 token 各走一遍；无效 token 返回 14001/HTML 提示。
    - SMTP 未配置返回 9008。
5. 媒体：
    - 文件夹统计与文件数一致；`search/type/folder/tags` 组合筛选。
    - 批量删除返回实际删除数；软删后列表不再出现。
    - 编辑 tags/alt/is_public 生效。
6. 回归：
    - 文章列表/详情（`praise/favorites` 字段）。
    - 每日推荐（收藏索引 `fav_u2a` 现在会被写入，确认推荐过滤没异常）。
    - 管理后台登录与 1102 权限。
    - 文件下载。

---

## 7. 风险与待确认

### 已识别的风险

1. **响应包裹不一致**：如果前端坚持 `code/message`，要么改前端 service 层，要么加全局包装；后者影响 210 条路由，不建议。
2. **收藏计数的双写**：收藏表是主数据，`article.favorites` 是缓存式计数；Redis 被清空或计数失败会出现偏差。现有代码里
   `favorites` 本来就是派生值，可接受，但需要监控日志。
3. **媒体库没有内容来源**：不接上传/登记时，管理后台会是空库；需要确认现有 `resource` 数据是否要导入。
4. **软删文件与物理文件**：不删物理文件会占空间；后续清理任务必须先检查文章引用，不能直接删 `resource`。
5. **订阅确认 GET 可能被邮件安全扫描器预取**：部分企业邮箱会提前访问链接导致「未点击已确认」。如果要严格，确认链接应落到一个带按钮的页面，再由用户
   POST 确认；这会比清单多一个交互步骤。
6. **`hexist` typo**：不修的话 `IncFavorites` 会直接失败；修了会影响现有（当前无调用方的）收藏计数逻辑，属于低风险修正。

### 需要你拍板的点

| 编号 | 决策                                             | 建议                                 |
|------|--------------------------------------------------|--------------------------------------|
| D1   | 响应包裹用 `errno/msg` 还是清单的 `code/message` | 用 `errno/msg`，前端适配             |
| D2   | 是否补 `POST /users/me/bookmarks`                | 必须补，否则收藏无写入口             |
| D3   | 收藏是否同步 `article.favorites` + 修 `hexist`   | 同步，顺手修 typo                    |
| D4   | 媒体库用新表还是扩 `resource`                    | 新表 `media_file/media_folder`，软删 |
| D5   | 管理端无权限码                                   | 保持 1102，前端兼容                  |
| D6   | `date` 返回类型                                  | 秒级时间戳（int64）                  |
| D7   | 订阅确认/退订返回 HTML 还是 JSON/跳转            | 极简 HTML 结果页                     |
| D8   | 产品包先静态配置还是建表                         | 先静态配置，或直接延后               |
| D9   | 收藏夹 CRUD                                      | 已完成（创建/重命名/删除）           |
| D10  | 媒体库是否导入现有 `resource` 数据               | 需要你确认数据来源                   |

确认后我按第 5 节的顺序开始，先做基础设施 + 收藏（P0），每完成一个模块给你一组 Linux 验证命令。


---

## 8. 实现结果（2026-12-05）

### 8.1 收藏夹 CRUD（2026-12-10 补充）

- 新增 `POST/PATCH/DELETE /api/v1/users/me/bookmark-folders`，实现位于 `BookmarkService` + `BookmarkFolderRepository`。
- 新增错误码 `13006`（名称已存在）、`13007`（数量上限）、`13008`（名称不合法）。
- 删除收藏夹会把夹内收藏复制到 `folder_id=0` 后再删原记录，避免收藏丢失。

已按本方案完成 P0/P1，代码全部合入，未导入现有 `resource` 数据（D10 仍待确认）。

### 8.1 实际路由

| 方法           | 路径                                       | 鉴权   |
|----------------|--------------------------------------------|--------|
| GET            | `/api/v1/users/me/bookmark-folders`        | 登录   |
| GET / POST     | `/api/v1/users/me/bookmarks`               | 登录   |
| DELETE         | `/api/v1/users/me/bookmarks/{article_id}`  | 登录   |
| GET / POST     | `/api/v1/users/me/read-later`              | 登录   |
| PATCH / DELETE | `/api/v1/users/me/read-later/{article_id}` | 登录   |
| POST           | `/api/v1/subscriptions`                    | 公开   |
| GET            | `/api/v1/subscriptions/confirm?token=`     | 公开   |
| GET            | `/api/v1/subscriptions/unsubscribe?token=` | 公开   |
| GET            | `/api/v1/admin/media/folders`              | 管理员 |
| GET / DELETE   | `/api/v1/admin/media`                      | 管理员 |
| DELETE / PATCH | `/api/v1/admin/media/{media_id}`           | 管理员 |
| GET            | `/api/v1/products`                         | 公开   |

### 8.2 需要前端对齐的契约

1. 响应包裹为 `{ "errno": 0, "msg": "ok", "used": 1.2, "data": ... }`，不是 `code/message`。
2. 登录失效返回 `1101`；管理端无权限返回 `1102`（不是 1103）。
3. 分页统一 `page`（从 1）/`size`（1–100），返回 `list,total,page,size,has_more`。
4. 时间字段均为秒级 int64：`date`、`bookmarked_at`、`added_at`、`created_at`、`updated_at`。
5. 收藏夹列表的虚拟夹 `id=0`、`name=""`、`is_default=true`；「全部收藏」文案由前端 i18n 兜底。
6. 收藏/稍后读的 `id`/`article_id` 就是文章 id；`likes` 对应 `article.praise`；`cover` 当前恒为 `""`；`category` 取首个分类名，
   `tags` 为标签名数组。
7. 新增了清单之外的 `POST /users/me/bookmarks`（body `article_id`、可选 `folder_id`），用于写入收藏。
8. `DELETE /users/me/bookmarks/{id}` 不传 `folder_id` 时从所有夹移除；传 `folder_id>0` 只删该夹。
9. 媒体列表 `type` 为字符串 `image/video/audio/document/archive/other`；`dimensions`、`duration`、`author`、`updated_at`
   无值时返回 `null`；`folder` 返回文件夹路径。列表额外返回 `total_size`，是当前筛选条件下全部文件的字节数之和，不受分页影响。
10. 媒体批删参数 `ids` 逗号分隔，单次上限 100，超限返回 `15006`。
11. 订阅返回 `{ "status": "pending" | "subscribed" }`；SMTP 未配置返回 `9008`；同邮箱 1 分钟限流返回 `1429`
    （已订阅用户直接返回成功，不受限流影响）。
12. 确认/退订为极简 HTML 结果页，不占用前端路由；确认 token 有效期 24 小时。
13. 产品包为静态配置 `config/products.conf`（JSON 内容），不落库；`category` 为空返回全部，按 `sort,id` 升序。

### 8.3 验证记录

- 在 OrbStack Ubuntu 24.04 arm64 上 `cmake -G Ninja && ninja` 全量通过（blog + gateway）。
- 启动服务后 `DBManager::MigrateAllTables()` 成功，6 张新表创建完成。
- 冒烟通过：登录、收藏增删查、稍后读增删改查、媒体文件夹统计/筛选/编辑/软删、订阅确认/退订/幂等/坏 token、产品分页与分类过滤、管理端
  1102、未配置 SMTP 的 9008。
- 冒烟数据已清理（测试用户、收藏、稍后读、订阅、媒体记录均删除）。
- `make orm` 改为优先使用 `chen-sdk-*/bin/orm`，避免旧 `bin/orm` 生成不兼容的小写代码。
