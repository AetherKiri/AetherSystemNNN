# 第三方声明

## Emberfall

Copyright © 2026 PorisRora。Emberfall 自有代码按 GPL-2.0-only 提供，涵盖当前运行库所用的自有源码。第三方组件的许可见下表。 [GPL-2.0 许可证](LICENSE)

## Aether 集成：授权记录与适用范围

本分支上方的许可声明保持不变。以下是已公开的授权记录，不能替代最终授权，也不授予额外权利。

- [Emberfall 上游讨论 #1](https://github.com/SIRENA-Core/SystemNNN-Emberfall/issues/1#issuecomment-6909365935) 以 `546d521` 为基线，讨论将 `core/`、`platform/render/`、`platform/scene/` 中约定的 Emberfall 自有源码及相关构建文件按 GPL-2.0-only 或 GPL-3.0-or-later 双许可，并另议官方 App Store / TestFlight 附加许可。双方在讨论中保留了最终文件清单和书面条款的确认步骤。
- [集成快照 `a898430` 的声明](https://github.com/AetherKiri/AetherSystemNNN/blob/a89843050136b30f0f8b158537f59b1cee3ead7d/THIRD_PARTY_NOTICES.md#L3-L5) 记录了原作者对该分支中 Emberfall 自有代码的 GPL-3.0-or-later 授权。不据此推定其他提交、新增文件或第三方代码获得同样授权。
- [Aether 1.2.4 的发行快照 `5eab9eb`](https://github.com/AetherKiri/AetherSystemNNN/blob/5eab9eb04c1ea4df8c090856efa171fdf1fdcd31/THIRD_PARTY_NOTICES.md#L3-L5) 仍记载 GPL-2.0-only。应将最终授权与实际构建的文件逐项对照，尤其是初始提案未纳入的 Android player / JNI、其依赖和各发行渠道。Apple 附加许可如已取得，也只在其书面范围内适用。适用的版权声明、第三方许可和对应源码义务不因本文改变。

## SystemNNN

原版引擎由 tinyan 开发。Emberfall 的脚本行为、文件格式和 UI 参数参考了原版。全屏转场和图层碎裂共用 Emberfall 自行生成的默认网格。 [移植记录](core/PORTING.md) · [SystemNNN 上游仓库](https://github.com/tinyan/SystemNNN)

## 随构建分发的组件

| 组件 | 许可与位置 |
| --- | --- |
| zlib | [zlib 许可证](core/third_party/zlib/LICENSE) |
| libpng | [libpng 许可证](core/third_party/libpng/LICENSE) |
| stb_vorbis | 构建包附带 MIT 许可文本。 [stb_vorbis 源码及许可](core/third_party/stb/stb_vorbis.c) |
| stb_image | 仅编译 JPEG 解码。MIT。 [stb_image 源码及许可](core/third_party/stb/stb_image.h) |
| VNTranslationTools 字符隧道 | MIT。 [VNTranslationTools 许可](platform/android/app/assets/licenses/VNTranslationTools-MIT.txt) |
| FFmpeg 8.1.3 | LGPL 2.1 或更高版本。默认 APK 和分离库接入包动态链接五个 FFmpeg 共享库。单库接入包将 FFmpeg 静态链接到 `libsystemnnn.so`。 [FFmpeg 源码](https://github.com/FFmpeg/FFmpeg/tree/n8.1.3) · [构建选项](platform/android/build_movie_codec.sh) |

APK 内附 FFmpeg 许可、对应源码地址和构建脚本。可从 FFmpeg 官方仓库下载构建所用的未修改源码，按仓库内的构建说明复现。单库接入说明提供使用修改版 FFmpeg 重新链接的步骤。 [FFmpeg n8.1.3 源码下载](https://codeload.github.com/FFmpeg/FFmpeg/tar.gz/refs/tags/n8.1.3) · [Android 构建说明](platform/android/BUILDING.md) · [单库重链接说明](platform/android/tyn/README.md#用修改过的-ffmpeg-重新链接单库) · [FFmpeg 分发清单](https://ffmpeg.org/legal.html)
