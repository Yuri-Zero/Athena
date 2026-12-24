# V2Extend 0.15.0 · 国名与国旗写入存档

> 版本隔离：本文件只说明 **V2Extend 0.15.0**。0.14.0 的源码、说明和发布包属于原来的 `v0.14.0` 标签与 GitHub Release，本次不改写、不移动旧标签。0.15.0 使用新的 `v0.15.0` 标签和新的 Release；安装包文件名仍按 Athena 发布约定叫 `Athena-1.0.zip`，实际插件版本以游戏日志中的 `V2Extend 0.15.0` 和 Release 标题为准。

V2Extend 0.15.0 给 `change_country_name`（修改国名）和 `change_tag_flag`（修改国旗）补上了存档持久化：**保存游戏时，把当前仍生效的覆盖写入 `.v2` 存档；读档或重启游戏后，在下一次渲染前恢复这些国名和国旗。**

## 本次新增

- 保存游戏（手动存档和自动存档均走同一套存档写入路径）时，在 `.v2` 文本存档末尾追加一个独立的顶层块 `athena_v2extend_country_customization`。
- 覆盖按国家 3 字母 TAG 保存，不依赖本次运行时的国家序号；读档时会按当前世界重新对应。
- 国名保存文本的 UTF-8 原始字节；旗图保存调用 `change_tag_flag` 时写的原始路径参数。两者用大写十六进制文本表示，避免引号、空格或中文在存档里引起歧义。
- 读档或重启后重新恢复国名，并重新查找/解码旗图。旗图缺失、损坏或所属 Mod 未加载时，不会影响读档和国名恢复，只会跳过那面旗并写 `save_persistence:` 日志。
- 使用 `""` 恢复默认后，下一次保存会移除对应条目；没有任何覆盖时不会向存档添加本块。旧存档没有本块时照常读入，不恢复任何覆盖。

## 仍可这样使用

```txt
RUS = {
    change_country_name = "Test Country"
    change_tag_flag = "gfx/flags/zz_athena_aurora.tga"
}
```

- 两个效果的参数、作用域、提示文字、错误处理和路径规则与 0.14.0 相同；该旧接口已在 0.16.0 移除，迁移方法和现行说明见主 [README](README.md) 的 [Cosmetic Tag 国家外观](README.md#cosmetic-tag-国家外观) 与 [旧脚本与存档](README.md#旧脚本与存档)。
- 设置覆盖后保存，再读同一档或重启游戏：国名仍为 `Test Country`，国旗仍为 Aurora。
- 用 `change_country_name = ""` / `change_tag_flag = ""` 恢复默认后保存，存档块中相应条目会被移除。
- 可以对多个国家分别设置；按 TAG 保存，读档时全部按当前世界恢复。
- 存档块位于存档最末尾，形如：

```txt
athena_v2extend_country_customization=
{
	names=
	{
		RUS=5465737420436F756E747279
	}
	flags=
	{
		RUS=6766782F666C6167732F7A7A5F617468656E615F6175726F72612E746761
	}
}
```

其中 `names` 的十六进制是国名文本（上例为 `Test Country`），`flags` 的十六进制是旗图参数（上例为 `gfx/flags/zz_athena_aurora.tga`）。这两行只作格式示例，不需要手工编辑存档。

## 兼容性与已知边界

- 需要 Athena 1.0 启动器、启用 V2Extend 0.15.0，以及已验证的 32 位 3.04 汉化版 `v2game.exe`（SHA-256 `27116AC6F1C9FD3B8D77EEE7B16A80E4B0BC0844681969AD6C674B8C8FF694B9`）。
- 0.14.0 或未安装 V2Extend 的进程不认识这个块：存档仍可读，但不会恢复改名/换旗；用 0.14.0 载入后再保存会把旧块覆盖掉。想保留存档中的覆盖请使用 0.15.0。旧存档或没有覆盖的存档没有这个块，行为和原版一致。
- 旗图按原始路径参数重新解析；若此时文件被删除、损坏、改名或 Mod 不再加载，该国只恢复失败，其他覆盖和整个存档仍正常。路径仍遵循 `change_tag_flag` 的安全相对路径规则，不接受绝对路径或 `..`。
- 存档读写不修改事件脚本、原版图片、本地化文件或游戏 EXE。存档仍是 `.v2` 文本格式。
- 这是把运行时覆盖写进存档，不是把国名/旗图改成静态 Mod 资源；未经过事件/决议设置的国名和国旗不会被写入。

## 验证摘要

- `build.cmd`：编译通过，`tests/test.cpp` 的 9 组断言全部 OK；`tests/flags.cmd` 通过。
- 在隔离的 3.04 汉化版 QA 游戏副本中，加载干净的老存档后执行事件，将俄罗斯改名为 `Test Country` 并换成 Aurora 旗；在游戏暂停菜单手动保存为新的 `.v2`。保存文件末尾出现上述块，日志记录 `save_persistence: wrote ...`。
- 结束进程重新启动游戏，从存档列表读回这个存档：读档完成前后日志记录 `save_persistence: loaded 1 country override(s)` 与 `save_persistence: restored 1 name(s), 1 flag(s)`；进入地图后顶栏国名和国旗均为 `Test Country` / Aurora，截图保存在本地 QA 证据目录（不入源码仓库）。
- 本版没有改写 0.14.0 标签、0.14.0 Release 或其附件。0.15.0 是新的代码提交、新的标签和新的 Release 附件。

## 发布内容

- `Athena-1.0.zip`：Athena 加载器（Athena.dll、AthenaLauncher.exe、配置与文档）和 V2Extend 0.15.0 插件（含 Hello 示例）。
- 仓库根目录的 [README.md](README.md) 是当前版本总说明；[dist/README.md](dist/README.md) 是随安装包分发的完整说明。
- 本文件是 0.15.0 的独立版本说明，用于区分旧的 0.14.0 文档与 Release。

## 校验值（SHA-256）

- `Athena-1.0.zip`（0.15.0）：`AD48840D4FD7B6BC6ACC4B4CA7BED3C326AEA712EF920EE62B5D456E3007CF10`
- `dist/Athena/plugins/V2Extend.dll`（0.15.0）：`DB7F18CB73024F3E39E8B1DDFD8E32EE2EAE98FF31CE38DCD2315458DA8FC6B9`
- 上一版 0.14.0 压缩包：`933D3BEAC04C04875C98CBFBE81B937650CDF841ACB1821E2FA8E16564F05450`（未改动，可用于回退）
