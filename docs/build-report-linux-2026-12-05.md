# zorn 固件卷 Linux 构建报告（2026-12-05）

## 结论

`SILICIUM_UEFI.fd` 已在本机构建成功，DEBUG 与 RELEASE 各一份，均为 3 048 576 字节（`0x300000`）。

| 目标 | SHA-256（SILICIUM_UEFI.fd） |
| --- | --- |
| DEBUG | `b3c922b22d8d1a9315f93e359f54d2a8fd31aa43f135c3e944f45e9c5803708d` |
| RELEASE | `09fcf674acfe57bf392178b33fe14466c920d86f02ee99527b2d623e16062fe3` |

`ZornBootMemoryDxe.efi`（DEBUG 35 328 B、RELEASE 17 920 B）已带 PE32+ 头、机器码 `0xaa64`；每次构建产出 54 个 AARCH64 模块。

## BootShim 与 boot.img（仅固件，无 payload）

用 `scripts/package-zorn-boot.py` 把 BootShim 与 FD 压成 Android boot header v4 镜像（gzip、无 ramdisk、无附加 DTB，仅供 `fastboot boot`）：

| 目标 | boot.img 大小 | SHA-256 |
| --- | --- | --- |
| RELEASE | 1 159 168 B | `05a23f04e8aee7e765ceb6dd2720ff641a9f36e4e51e459f5dee071ba5cc0adc` |
| DEBUG | 1 273 856 B | `e529e7d5e0a89eedd3f5ab4030eed915720c1e19de589047c23bc229f1a207e8` |
| BootShim.bin（PAYLOAD_SIZE=0） | 4096 B | `67f87de6007aaac7ffb2ef87811d2bb40d41e0740627ecf5e726a62bced37993` |

已核验：解压后为 `shim(4096) + FD(3145728) = 3149824` 字节，Android 头 `kernel_size`／`ramdisk_size=0`／header_version=4 与封装脚本断言一致。

**这不是可直接进 UniXNU 菜单的镜像。** `make-zorn-payload.py` 需要预链接内核（约 120 MiB）和对应 ADT，二者只能在 macOS + Xcode 的 iOS 26 构建链产出，本机无法生成。因此当前 boot.img 里没有 `EFI/UniXNU/unixnu.toml` 的 ZORNESP FAT 负载，开机只会进固件本身，看不到启动菜单；`--pre-dxe-watchdog` 也因此用不了（它要求 ZORNESP 引导扇区标记）。

## 构建环境

- 主机：Linux x86_64，2 核，无 root，无 macOS
- 板级包：`Furina8549/uefi-zorn`（`Platforms/Xiaomi/zornPkg` + `Resources/Configs/zorn.toml`，经 `scripts/stage-into-mu.sh` 软链接进上游）
- 上游：`Project-Silicium/Mu-Silicium` @ `42fe563791e51bf5500c2e470ed294ca0c94b97c`
- EDK II：Mu_Basecore `3c9c7b2`（由该上游提交带入）
- 编译器：clang-r536225 实体二进制（`--clang-bin /home/user/edk2bin`），绕开 AOSP clang wrapper
- 入口：`./unixnu build firmware --uefi ../../Mu-Silicium --clang-bin /home/user/edk2bin`（默认 DEBUG，`--target RELEASE` 出发布版）

## 过程中必须解决的三个阻断

1. **PACKAGES_PATH 指向不存在的 `{tree}/drivers/DarwinBoot`**
   `board.toml` 的 `[os_overrides."ios-26.6.2-23G90".components] include = []` 把驱动集合清空，tree 里不会出现 `drivers/DarwinBoot`，但 `[firmware] packages` 仍然引用它。
   处理：固件卷与 OS 配置无关，改用默认 OS 配置（未传 `--os`）构建，此时 `include` 生效、`drivers/*` 正常链接。

2. **缺 `Binaries` 子模块**
   报 `Binaries/giulia/QcomPkg/Drivers/EnvDxe/EnvDxeEnhanced.inf is not found in packages path`，来自 `SiliciumPkg.dsc.inc` 的跨设备引用。
   处理：初始化 `Binaries`（`Project-Silicium/Device-Binaries`，检出 `a1501e0c`，约 634 MB）。

3. **子模块不齐**
   除 `Common/Mu`、`Common/Mu_OEM_Sample`、`Silicium-ACPI`、`OpensslLib/openssl` 外，实际还需要上一条的 `Binaries`；`board.toml` 的 `submodules` 列表没列它。

## 与已核验 FD 的差异

`docs/build-and-handoff.md` 记录的已核验 FD 是
`1bf94507996700b508474956f5d7f96fa7df764201951b0ce8e5ce8b592a11ab`（v572 时期的固定输入）。
本次两份产物哈希都不同，差异来源可确定的有：

- Mu_Basecore 版本：文档固定 `cfb93724a06ff86ff5ba971413368a7809ee42a5`，本次为 `3c9c7b2`；
- 编译工具：clang-r536225 + CLANGPDB；
- 模块清单受 `Build/zornPkg/{target}_CLANGPDB/AARCH64` 全部 54 个模块影响。

因此这两份 FD 属于“能编译、结构合法”，**不是 handoff 文档里那个已实机验收的二进制**。上机前应重新核对 FD 装载基址 `0xA7100000`、大小 `0x300000`、BootShim 邮箱 `0xA7601000` 与解压窗口 `0xA8000000`–`0xB8000000`。

## 尚未产出

- 带 ZORNESP FAT 负载（内核 + ADT + 菜单）的完整 boot.img —— 需 macOS 构建链
- 板上写入/回滚流程（不属于构建）

## 复现命令

```sh
# 1. 上游
git clone --filter=blob:none https://github.com/Project-Silicium/Mu-Silicium.git
git -C Mu-Silicium checkout 42fe563791e51bf5500c2e470ed294ca0c94b97c
git -C Mu-Silicium submodule update --init --depth 1 -- \
  Common/Mu Common/Mu_OEM_Sample Silicium-ACPI \
  Silicon/Silicium/OpensslPkg/Library/OpensslLib/openssl Binaries

# 2. 板级包
sh uefi-zorn/scripts/stage-into-mu.sh Mu-Silicium

# 3. 构建（UniXNU 工作区）
./unixnu build firmware --target RELEASE --uefi ../../Mu-Silicium --clang-bin /home/user/edk2bin

# 4. 封装（无 payload 的 fastboot boot 镜像）
python3 scripts/package-zorn-boot.py --fd .../SILICIUM_UEFI.fd -o zorn-RELEASE-boot.img
```
