# 编码规范

本仓库沿用 florrio-wave 项目的格式与命名约定。
下列配置是唯一事实来源；新增文件按同一规则书写，不再另立风格。

## 格式化配置

| 文件 | 工具与版本 | 作用范围 |
| --- | --- | --- |
| `.editorconfig` | 编辑器 | UTF-8、LF、末尾换行、去行尾空白、2 空格缩进 |
| `.clang-format` | clang-format 21 | C++20：100 列、2 空格、Attach 大括号、单行语句补花括号 |
| `.cmake-format.yaml` | cmakelang 0.6.13 | CMake：100 列、悬挂对齐、命令不排序 |
| `.prettierrc.json` | Prettier 3 | JSON、JavaScript、HTML、CSS：100 列、单引号、尾随逗号 |
| `.prettierignore` | Prettier 3 | 原件、证据与黄金夹具不参与格式化 |

## C++

- 类型、枚举与结构体用 `PascalCase`；函数、变量、`constexpr` 常量与枚举值用 `snake_case`。
- 命名空间写成 `world::<domain>`，闭合处注明 `}  // namespace world::<domain>`。
- 头文件以 `#pragma once` 开始。包含顺序为项目头、第三方头、标准库，三段之间空行，段内按字母序。
- 单行 `if`/`for` 必须带花括号；格式化器不重排包含顺序，也不拆分字符串字面量。
- 注释记录证据来源（原客户端偏移、构建号、观测日期）与取舍原因，不复述代码表面行为。

## CMake

- 命令小写、关键字大写，参数按 100 列悬挂对齐。
- 命令与参数不排序：构建选项顺序可能影响后续 configure。

## JavaScript、JSON 与 HTML

- ESM、单引号、分号、尾随逗号、100 列。
- 诊断 JSON 的键沿用协议字段的 camelCase；C++ 侧的对应成员仍用 snake_case。
- 采集证据（`reference/`、`docs/protocol/fixtures/`、`docs/protocol/evidence/`）保持原始字节，不参与格式化。

## Markdown

- 中文正文与表格由作者手动换行，保持紧凑表格（`| --- |`），不交给 Prettier。

## 校验

```sh
clang-format --dry-run --Werror --style=file $(git ls-files '*.cpp' '*.hpp')
cmake-format --check CMakeLists.txt cmake/*.cmake
npx prettier --check "**/*.{json,js,mjs,html,css}"
```
