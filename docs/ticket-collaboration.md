# 工单协作后端接口（需求 / 缺陷 / 任务通用）

范围：工单评论、评论提及、活动时间线、关注/取消关注，以及由此产生的站内通知。工单类型 `ticket_type` 统一为 `requirement` /
`bug` / `task`，工单 ID 使用各自主键。

所有接口需要登录（Cookie Session），并沿用现有 RD 权限：无权限或跨组织返回 `1102`，不通过“未找到”掩盖越权。

## 1. 评论

### 列表

`GET /api/v1/tickets/{ticket_type}/{ticket_id}/comments?page=1&size=20`

```json
{
  "code": 0,
  "data": {
    "list": [
      {
        "id": 1001,
        "ticket_type": "bug",
        "ticket_id": 42,
        "org_id": 3,
        "content": "**复现步骤**已补充……",
        "author": { "id": 12, "name": "陈屿", "avatar": "", "role": "developer" },
        "reply_to": {
          "id": 998,
          "author": { "id": 8, "name": "苏晚", "avatar": "" },
          "content_excerpt": "我在 iOS 18 上也能复现……"
        },
        "mentions": [{ "user_id": 8, "name": "苏晚" }],
        "created_at": 1766300000,
        "updated_at": 1766300000,
        "can_edit": true,
        "can_delete": true
      }
    ],
    "total": 1,
    "page": 1,
    "size": 20,
    "has_more": false
  }
}
```

- 列表按 `create_time, id` 升序；默认 `size=20`，最大 100；`has_more` 由统一分页工具计算。
- `author.role` 为字符串：`member | reporter | developer | dev_lead | org_admin`。`reply_to.author` 不带角色。
- `reply_to` 无回复时为 `null`；回复目标被删除时也返回 `null`。
- `mentions` 是持久化的被提及用户 ID 与用户名；`can_edit` 仅作者本人；`can_delete` 为作者本人或平台管理员/`DEV_LEAD`。

### 发表评论

`POST /api/v1/tickets/{ticket_type}/{ticket_id}/comments`

```json
{
  "content": "文字支持 Markdown，最多 5000 字符",
  "reply_to_id": 0,
  "mentioned_user_ids": [8, 15]
}
```

- `content` 必填，去掉首尾空白后 1–5000 字符（按 UTF-8 字符数）。
- `reply_to_id` 可选，`0` 或省略表示不是回复；必须存在、属于同一工单且未删除。
- `mentioned_user_ids` 可选，正整数数组；去重，每个用户都必须是本组织 `APPROVED` 且未删除成员，否则返回 `16004`。
- 成功返回单条评论对象（字段同列表项，含 `can_delete`）。
- 自动关注：评论作者首次评论自动成为关注者；被 `@` 的用户自动关注（第一次或重新被 `@`）；用户主动取关后，普通评论/编辑不会恢复其关注，只有再次被指派或被
  `@` 才恢复。
- 通知：关注者（除去评论者、被 `@` 者）收到 `ticket_comment`；被 `@` 者收到 `ticket_mention`。链接为
  `/rd/{requirements|bugs|tasks}/{id}?comment={comment_id}`。

### 编辑评论

`PATCH /api/v1/tickets/{ticket_type}/{ticket_id}/comments/{comment_id}`

```json
{
  "content": "修改后的正文",
  "mentioned_user_ids": [8, 20]
}
```

- 只有作者本人可以编辑，否则 `16005`。
- `content` 必填，规则同发表。
- 传入 `mentioned_user_ids` 时用它重新计算提及（同样校验本组织成员）；不传则沿用原提及列表。
- 只向“本次新增被提及”的用户发 `ticket_mention`，不重复通知旧提及。
- 成功返回更新后的评论对象。

### 删除评论

`DELETE /api/v1/tickets/{ticket_type}/{ticket_id}/comments/{comment_id}`

- 作者本人，或平台管理员 / 组织 `DEV_LEAD`。
- 逻辑删除；返回 `{ "deleted": 1 }`。已删除的评论不再出现在列表、回复预览和评论计数中。

## 2. 活动时间线

`GET /api/v1/tickets/{ticket_type}/{ticket_id}/activities?page=1&size=30`

```json
{
  "code": 0,
  "data": {
    "list": [
      {
        "id": 501,
        "ticket_type": "bug",
        "ticket_id": 42,
        "org_id": 3,
        "action": "status_changed",
        "field": "status",
        "from_value": "待处理",
        "to_value": "处理中",
        "meta": { "from_status": 0, "to_status": 1 },
        "actor": { "id": 12, "name": "陈屿", "avatar": "" },
        "created_at": 1766300000
      }
    ],
    "total": 1,
    "page": 1,
    "size": 30,
    "has_more": false
  }
}
```

- 按 `id` 倒序（最新在前）；默认 `size=20`，最大 100。
- `action`：
  `created | status_changed | assignee_changed | priority_changed | severity_changed | deadline_changed | title_changed | description_changed | related_changed | category_changed | iteration_changed | deleted`。
- `from_value` / `to_value` 是给展示用的值（状态、优先级、指派人名等）；无值时为 `null`。`description_changed` 不保存正文，两个展示值为
  `null`。
- `meta` 是原始值 JSON：状态 `{from_status,to_status}`；负责人 `{from_assignee_id,to_assignee_id}`
  ；优先级/严重度/截止时间用对应字段前缀键；关联需求/缺陷 `{from_requirement_id,to_requirement_id}` /
  `{from_bug_id,to_bug_id}`。
- 工单创建、字段变化和批量删除由 `RequirementService` / `BugService` / `TaskService` 写入，不依赖前端传活动。

## 3. 关注

`POST /api/v1/tickets/{ticket_type}/{ticket_id}/watch`

`DELETE /api/v1/tickets/{ticket_type}/{ticket_id}/watch`

- 均为幂等操作。返回 `{ "is_watching": true, "watcher_count": 3 }`。
- 创建者、负责人、评论者自动关注；取关后保留一条 `is_deleted=1` 的占位记录，普通编辑/评论不会自动恢复，只有再次被指派或被 `@`
  才恢复。
- 关注者会在“别的成员发表新评论”和“工单状态发生变化”时收到站内通知。

## 4. 工单详情扩展

`GET` 现有三个详情接口的 `data` 中追加：

- `is_watching`：当前登录用户是否关注；
- `watcher_count`：当前有效关注者数；
- `comment_count`：未删除评论数。

三个接口分别是：

- `GET /api/v1/requirements/{id}`
- `GET /api/v1/bugs/{id}`
- `GET /api/v1/tasks/{id}`

## 5. 站内通知

- 新类型：`ticket_comment`、`ticket_mention`、`ticket_status_changed`。
- 新分配负责人继续使用原有 `requirement_assigned` / `bug_assigned` / `task_assigned`，但改由工单协作服务统一发送，避免一次编辑发两条。
- 通知列表对这些类型返回：`ticket_type`、`ticket_id`、`org_id`、`comment_id`、`link`；`params` 同时带 `ticket_type` /
  `ticket_id` / `org_id` / `link`。
- 文案键：`notification.ticket_comment.{title,content}`、`notification.ticket_mention.{title,content}`、
  `notification.ticket_status_changed.{title,content}`，中英文均已补齐。
- 状态变化只通知关注者；评论者通知关注者；被 `@` 者只收到提及通知，不重复收评论通知。

## 6. 错误码

| code    | 含义                                 |
|---------|--------------------------------------|
| `16001` | 评论不存在                           |
| `16002` | 评论内容不合法（空或超过 5000 字符） |
| `16003` | 回复的评论不存在（或不属于当前工单） |
| `16004` | 被提及用户无效（不是本组织有效成员） |
| `16005` | 无权操作该评论                       |
| `16006` | 评论过于频繁（10 秒内最多 5 条）     |

`ticket_type` 非法沿用 `8004`；工单不存在按类型返回原 RD 错误码；跨组织/无权限返回 `1102`。

## 7. 数据表

- `ticket_comment`：评论正文、回复目标、作者、软删标记。
- `ticket_comment_mention`：评论与用户提及关系，`(comment_id,user_id)` 唯一。
- `ticket_activity`：活动、展示值、原始 `meta`。
- `ticket_watcher`：关注关系，`(ticket_type,ticket_id,user_id)` 唯一，`is_deleted` 表示已取关。

四张表均已在 `src/Blog/DB/DBManager.cc` 的建表和迁移列表中注册，并已生成对应 ORM。

## 8. 运行规则

- 评论限流：同一用户对同一工单 10 秒内最多 5 条，Redis 滑动窗口实现，超限返回 `16006`；Redis 不可用时返回 `9009`，不绕过限流。
- 关注关系回填：模块启动后由 `ticket:watcher_backfill` 任务扫描本次上线前已存在的需求/缺陷/任务，补齐创建者、负责人的关注关系（含已取关记录视为已存在，不会恢复用户主动取关的关系）；每
  30 分钟检查一次，跨实例/重启每天最多成功执行一次，任务幂等。
- 时间字段统一为秒级 Unix 时间戳；分页响应统一 `list/total/page/size/has_more`，默认 `size=20`、上限 100。
