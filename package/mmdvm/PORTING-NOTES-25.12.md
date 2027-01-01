# MMDVM Suite 移植到 OpenWrt 25.12.4 记录

目标平台：x86_64（x86/64，gcc 14.3.0 musl），SDK 构建。
构建根目录：`sdk/openwrt-sdk-25.12.4-x86-64_gcc-14.3.0_musl.Linux-x86_64/`

## 一、已完成并编译通过的包（产物见 build-apks/）

| 包 | 版本 | 状态 |
|---|---|---|
| mmdvm-cal | 1.3.0 | ✅ 通过 |
| p25-clients | 1.3.0-r2 | ✅ 通过 |
| ysf-clients | 1.2.0-r2 | ✅ 通过 |
| nxdn-clients | 1.3.0-r1 | ✅ 通过 |
| dapnet-gateway | 1.3.0 | ✅ 通过（已打补丁） |
| libwxwidgets | 3.0-r6 | ✅ 通过 |
| libmmdvm | 1.2.0-r1 | ✅ 通过（链接 liblua.so.5.1.5） |

## 二、已做的源码/构建修复

1. **dapnet-gateway/patches/002-cstdint.patch（新增）**
   GCC 14 不再间接暴露 `<cstdint>`，`Conf.cpp` 使用 `uint32_t` 报
   `'uint32_t' was not declared in this scope`。补丁在 Conf.cpp 增加
   `#include <cstdint>`。

2. **ircddb-gateway/Makefile：更新 PKG_MIRROR_HASH**
   旧哈希是老版本 buildroot 打包生成的；25.12 buildroot 重新 git archive
   后哈希变化导致校验失败（expected 4e1d1c…，got e5f30c…）。
   已将 `PKG_MIRROR_HASH` 更新为当前构建根重打包得到的值
   `e5f30c6cf166aaafdcfe52417bc1f5349ab6a3724692337ac955d8a08b8cbcc7`。

3. **mmdvm-luci：去掉自定义主题与呼号显示页面（2026-12-14）**
   目标：只保留 LuCI 登录页 + 电台（admin/mmdvm）页面。
   - 删除 `luci-theme-bootstrap-mmdvm/` 整个子包（含 cascade.css、header/footer、
     30_luci-theme uci-defaults），顶层 Makefile 同步去掉
     `LUCI_THEME_BOOTSTRAP_MMDVM` 配置项与对应 install 调用；
     `luci-app-mmdvm/Makefile` 去掉 `+luci-theme-bootstrap-mmdvm` 依赖，
     改回 25.12 自带的 `luci-theme-bootstrap`。
   - 删除 `controller/mmdvm/public.lua` 与视图 `dashboard/lastheard/lh/lc/
     livecall/lastpocsag/footer.htm`；`index.lua` 的根节点改为
     `alias("admin","mmdvm")`（无 `/etc/MMDVM.ini` 时退回 `alias("admin")`），
     登录后直接进电台页面。
   - 日志页 `logread.htm` 的 XHR 轮询地址改到
     `admin/mmdvm/logread`，轮询函数 `action_logread` 移入 `admin.lua`。
   - 删除 `htdocs/`（mmdvm.css、LED 字体、Framework7 图标、rotate-device.png），
     这些只服务于已移除的呼号大屏；日志页样式改为内联 `<style>`。
   - `40_luci-mmdvm` 增加 `uci -q delete luci.themes.Bootstrap_MMDVM`，
     清理老设备上残留的主题注册。

4. **nxdn-clients / p25-clients：修「开启不启动 + 权限不足」（2026-12-14）**
   根因：`install` 段用 `$(CP) -a files/*` 继承源码树权限，而 Windows/zip 来源的
   目录里 init.d 脚本、`*HostsUpdate.sh` 没有可执行位，装到设备上是 0644，
   于是 `/etc/init.d/nxdngateway enable|restart` 直接 `Permission denied`；
   同时 `99_*gateway-init` 只会在首次启动时**关闭**服务，从不 enable/start。
   - 两个 Makefile 的 install 改为显式 `$(INSTALL_BIN)`（init.d、uci-defaults、
     usr/sbin 脚本）与 `$(INSTALL_CONF)`（ini），`/etc/mmdvm` 下统一
     `chmod 0755` 目录、`0644` 文件，末尾再补一次 `chmod 0755` 兜底。
   - 新增 `postinst`：修正可执行位；若 `mmdvm.NXDN.Enable` / `mmdvm.P25.Enable`
     为 1 则 enable + restart（升级后不会停在停用状态）。
   - `99_nxdngateway-init` / `99_p25gateway-init` 改为：`chmod 0755` + 按 Enable
     值 enable/start 或 stop/disable。
   - 四个 init 脚本（nxdngateway/nxdnparrot/p25gateway/p25parrot）重写：
     启动前 `mkdir -p /var/log/mmdvm` 并 0775；校验二进制 `-x` 与 ini 存在并
     `logger` 明确报错；加 `service_triggers` 监听 `mmdvm` 配置变化，
     `reload_service` 在 `Enable=0` 时直接返回（避免 LuCI 关闭后又被触发器拉起）。
   - `PKG_RELEASE`：nxdn-clients 1→2，p25-clients 2→3。

5. **ysf-clients 补回 YSFReflector（2026-12-14）**
   `patches/001-makefile.patch` 原本把 `YSFReflector` 从上游 `SUBDIRS` 里删掉了，
   本次改为保留 Reflector（补丁只剩一行注释变更），并补齐运行所需：
   - `files/etc/YSFReflector.ini`：`Daemon=0`（procd 前台托管）、
     `Port=42100`（避开 YSFGateway 的 42000）、`BindAddress=0.0.0.0`
     （留空会让 Conf.cpp 的 `strtok` 返回 NULL，`std::string(NULL)` 直接崩）。
   - `files/etc/init.d/ysfreflector`：START=96，`procd_set_param command
     /usr/sbin/YSFReflector $CONF`（**必须传 ini 路径**，否则 main() 用默认
     `/etc/YSFReflector.ini`）、`respawn 3600 5 5`、`stdout/stderr 1`、
     启动前建 `/var/log/mmdvm`、`service_triggers` 监听 `mmdvm`。
   - `files/etc/uci-defaults/99_ysfreflector-init`：`mmdvm.YSFReflector.Enable`
     默认 1 并 enable/restart，可 `uci set ... Enable=0` 关掉。
   - Makefile：安装 `YSFReflector/YSFReflector`；install 段改为显式
     `$(INSTALL_BIN)/$(INSTALL_CONF)` + `/etc/mmdvm` 统一 0755/0644；
     conffiles 增加 `/etc/YSFReflector.ini`；postinst/prerm 覆盖三个服务；
     `Build/Prepare` 里把 Reflector 的 `::gmtime(` 换成 `::localtime(`
     （与 002 补丁对 Gateway 的处理一致，避免东八区日志按 UTC 切日期）。
   - 上游该版本 Reflector 是纯 C++（Conf/Log/Network/UDPSocket/Timer），
     不依赖 wxWidgets，musl + GCC 14 下无 cstdint 类问题。
   - `PKG_RELEASE` 4→5；`DEPENDS` 不变，补 `USERID:=mmdvm:mmdvm`。

## 三、尚未完成 / 待处理项（按顺序继续）

### 1. ircddb-gateway（编译中断前未出现致命错误）
哈希修复后已进入 C++ 编译阶段（Common / ircDDB / ircDDBGateway / TimeServer），
继续执行即可：

```
make package/ircddb-gateway/compile V=s -j2
```

若 GCC 14 报缺类型/缺头文件，参照 dapnet 的做法在 `ircddb-gateway/patches/`
补 `<cstdint>` / `<cstdio>` 等头文件补丁。

### 2. mmdvm-host（尚未编译，整套套件的核心）
依赖 ysf/p25/nxdn/dapnet/ircddb。继续：

```
make package/mmdvm-host/compile V=s -j2
```

预判风险：老 g4klx 系代码在 GCC 14 下可能出现
`uint32_t/uint16_t 未声明`、隐式 `int` 转换警告升级为错误等；
按报错在 `mmdvm-host/patches/` 下补头文件补丁。
另外 `TARGET_CFLAGS += -std=c++0x` 可按需改为 `-std=gnu++11`。

### 3. ysfbmdirect（Makefile 需要重写）
- 文件注释/描述为 GBK 乱码；
- `PKG_SOURCE_VERSION:=HEAD`、`PKG_MIRROR_HASH:=skip`，25.12 下载规范下不可靠；
- 缺少标准的版本/源码哈希定义。
应改为与其它包一致的固定 commit + 校验哈希写法（源码仓：
https://github.com/stefanolande/YSFBMDirect ）。

### 4. mmdvm-luci（旧版 Lua LuCI 封装，建议按现代 luci.mk 精简）
- 顶层 `mmdvm-luci/Makefile` 手工实现了 SrcDiet/JsMin/CssTidy/i18n 逻辑，
  25.12 的 `feeds/luci/luci.mk` 已自动处理 luasrc/htdocs/root/ 与压缩、翻译；
  建议删掉顶层自定义编译逻辑，只保留两个子包（luci-app-mmdvm、
  luci-theme-bootstrap-mmdvm）走 luci.mk。
- 依赖需复核：旧声明 `+libubus-lua +libubox-lua +luci-compat`；
  25.12 下 nixio/jsonc/sys/util 等 Lua 运行时由 `luci-lua-runtime` 提供，
  建议应用依赖改为 `+luci-lua-runtime +luci-compat +libubus-lua +libubox-lua`。
- 应用为旧版 Lua 控制器（`luasrc/controller` + CBI），运行期依赖
  `luci-compat`；需在真实设备上验证菜单、CBI 表单与 dmrid.lua（ubus/uloop）。
- `root/` 目录（dmrid 服务、acl json、uci-defaults）由 luci.mk 自动安装，
  迁移时不要遗漏。

### 5. 小项
- `dapnet-gateway`、`mmdvm-cal` 的 `PKG_RELEASE:=0` 建议改为 `1`（规范 r≥1）。
- 各包 `wget http://42.194.130.14/...` 等更新脚本为运行期行为，与编译无关，
  上线前需核对数据源可用性。

## 四、复现步骤

```
# 1. 解压 25.12.4 x86/64 SDK
# 2. feeds.conf 增加本地源：
src-link mmdvm <本 feed 所在绝对路径>
# 3.
./scripts/feeds update -a
./scripts/feeds install -a
make defconfig
# 4. 逐包编译（示例）
make package/p25-clients/compile V=s -j2
make package/ircddb-gateway/compile V=s -j2
make package/mmdvm-host/compile V=s -j2
```

产物目录：`bin/packages/x86_64/mmdvm/`（25.12 为 .apk 格式，非旧版 .ipk）。
