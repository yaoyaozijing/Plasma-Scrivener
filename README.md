# Scrivener 写作目标 — Plasma 小组件

选定一个 Scrivener 项目，显示它的目标进度和写作历史。只读取项目，从不写入。

- **面板上**：上下两条进度条，上面是单次目标，下面是草稿（Draft / 编纂组）目标。悬停显示数字，点击展开。
- **展开后或在桌面上**：两个目标的数字、剩余量、截止日期，最近 30 个有记录日子的柱状图，以及写作天数、合计、平均和最佳一天。
- 支持中文、英文、日文。

## 安装

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
```

依赖：`extra-cmake-modules`、`qt6-base`、`qt6-declarative`、`ki18n`、`kpackage`、`kirigami`、`kcmutils`、`libplasma`。

安装后在面板或桌面上「添加小组件」，搜索 “Scrivener”，再在小组件的设置里选择项目。设置里会列出收藏和最近的项目，默认使用 Krunner-Scrivener 插件的来源设置（没有该插件时读取 `~/.config/Scrivener/Scrivener.conf`），也可以单独指定配置文件或 Wine 前缀。

## 数字从哪里来

| 数字 | 来源 |
| --- | --- |
| 目标、单位、截止日期 | `.scrivx` 的 `ProjectTargets` |
| 草稿字数 | 直接数草稿各文稿的正文，遵守目标的「只计入编译的文稿」和「仅当前编纂组」 |
| 单次字数 | Windows 版：Scrivener 保存的本次写作数；macOS 版：写作历史中本次开始以来的合计 |
| 写作历史 | `Files/writing.history` 和 `RecentWritingHistory` |

- 数字以磁盘上的内容为准，Scrivener 保存后约两秒更新。
- 字数规则与 Scrorg 相同：每个汉字、假名计 1，西文每词计 1，标点不计字数。Scrivener 按词切分中文，并把换行也计入字符，所以草稿字数会与它显示的略有差别。
- 编纂组是「当前选择」或已保存的搜索时无法得知其内容，按整个草稿计算。
- 正文在后台线程中统计，每篇的结果按文件大小和修改时间缓存，只重读改过的文稿。每分钟检查一次，只看文件时间。

## 测试

```bash
cmake -B build-test -DBUILD_TESTING=ON && cmake --build build-test && ctest --test-dir build-test
```

`3rdparty/wordcount` 是 WordCount SDK 中的计数部分，原样收录。
