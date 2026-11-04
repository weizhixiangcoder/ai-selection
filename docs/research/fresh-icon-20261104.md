# 清新基础版图标验证（2026-11-04）

## 范围与实现

- 仅更新 `assets/icons/ai-selection.svg` 和原有 16/24/32/48/64/128/256/512 尺寸的 `ai-selection.png`，另新增本文。
- SVG 使用 apply_patch 编辑；沿用圆角底板、选区四角和单颗四向星芒，不引入文字、小装饰、外部图片或字体依赖。
- 薄荷绿至湖蓝底色为 `#D8FFF0 → #A0EEDC → #62CADD`，选区为深青 `#106B73`，星芒为深湖蓝 `#075985`。深色主体改善浅色底上的小尺寸分辨；选区外移至 16/48 坐标，保持 4 单位描边。
- 遵循现有 Qt6/DTK6 和 hicolor/Qt Resource 资源命名，不迁移 DCI，不修改 CMake、changelog、workflow，不执行 Git 提交。
- 未读取或操作被禁止的未跟踪文件及真实凭据；测试仅运行两项图标相关用例，使用隔离配置、offscreen 和私有 D-Bus，不连接真实桌面或云端服务。

## 基线

- 现有资源为 1 个 SVG、8 个 RGBA PNG，尺寸及名称与 CMake 资源清单一致。
- 现有 `build/settings-feedback-tests settingsHaveDedicatedApplicationIcon autostartUsesDedicatedApplicationIcon` 在下述隔离环境运行，结果 `4 passed, 0 failed`，包含初始化和清理。
- `ctest --test-dir build -N` 列出 12 组测试，但不包含这两项图标专项，因此直接运行专项二进制。未宣称完整 CTest 通过。

## 渲染和验证命令

工作目录为 `/home/wzx/ai-selection`；使用已安装的 librsvg `rsvg-convert 2.60.0`，不新增依赖。

```bash
for size in 16 24 32 48 64 128 256 512; do
  rsvg-convert --width "$size" --height "$size" \
    --output "assets/icons/${size}x${size}/ai-selection.png" assets/icons/ai-selection.svg
done
identify assets/icons/*/*.png

preview_dir=/tmp/ai-selection-fresh-icon-20261104-vUkQOd
cmake -S . -B "$preview_dir/build" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build "$preview_dir/build" --target settings-feedback-tests -j2
mkdir -p "$preview_dir/updated/"{config,data,cache,runtime}
chmod 700 "$preview_dir/updated/runtime"
env XDG_CONFIG_HOME="$preview_dir/updated/config" \
  XDG_DATA_HOME="$preview_dir/updated/data" \
  XDG_CACHE_HOME="$preview_dir/updated/cache" \
  XDG_RUNTIME_DIR="$preview_dir/updated/runtime" \
  AI_SELECTION_SYNTHETIC_SESSION=1 QT_QPA_PLATFORM=offscreen QT_STYLE_OVERRIDE=Fusion \
  dbus-run-session -- "$preview_dir/build/settings-feedback-tests" \
  settingsHaveDedicatedApplicationIcon autostartUsesDedicatedApplicationIcon
python3 "$preview_dir/verify-assets.py"
git diff --check
```

- 新建临时构建目录，资源 RCC 与测试二进制均重新构建，40/40 步成功；不使用旧二进制证明新资源有效。
- 更新后专项：`4 passed, 0 failed, 0 skipped`（两项用例加初始化/清理）。图标读取覆盖全部八档尺寸；自启动继续使用 `Icon=ai-selection`。
- 资源检查：SVG XML 可解析，恰好 1 SVG + 8 PNG；八档 PNG 均为预期尺寸、RGBA、透明边缘，逐像素等于相同 SVG 的重新渲染，全部通过。
- `git diff --check` 通过；本任务实际写入仅九个图标资源与本文。结束时仓库出现其他协作者的范围外改动（含 CMake 和应用源码），全仓“恰好九个改动”的守卫因此失败；未读取这些差异、未修改或回退，改为单独核对图标写集。

## 主 agent 视觉评审材料

- 亮/暗背景、16/24/32/48/64 原生像素与 16px 最近邻放大合成预览：`/tmp/ai-selection-fresh-icon-20261104-vUkQOd/fresh-icon-review.png`。
- 512px 透明背景渲染：`/tmp/ai-selection-fresh-icon-20261104-vUkQOd/fresh-icon-512.png`。
- 机器校验输出：同目录 `asset-validation.txt`；更新后专项输出：`updated-icon-tests.txt`。
- 已查看合成预览，16px 保留四角选区与中心星芒的分离轮廓；待主 agent 最终视觉评审。
- 上述 PNG 是资源渲染预览，不是真实 DDE 窗口截图。未安装、打包或验证实际 Dock/托盘主题，未运行全量回归。
