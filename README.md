# Linux Mint Xfce 农历时钟

给 Linux Mint / Xfce 面板加一个农历时钟插件：面板上显示时间与日期，农历信息在悬浮提示和点击弹出的月历里（每天显示农历日、二十四节气与节日）。

用 C + GTK3 + libxfce4panel 编写的原生面板插件（`.so`），不依赖 genmon 等外部脚本。

## 截图

面板：

![面板](screenshots/panel-clock.png)

点击弹出的农历月历：

![月历](screenshots/calendar.png)

## 功能

- 面板两行显示，字体与系统自带时钟一致：
  ```
      19:45          ← Sans Bold 8
  2026-12-18         ← Sans 8
  ```
- 鼠标悬浮提示：`冬月初十 星期五 18 十二月 2026`
- 点击面板项弹出月历：
  - 每个日期下方显示农历日，初一显示月名（冬月 / 腊月）
  - 节日红色（元旦、春节、中秋、腊八、除夕…），二十四节气青色（冬至、小寒…）
  - 今天实心蓝底高亮；点击其他日期显示半透明选中态
  - 年、月分开选择（`‹ 2026 ›` `‹ 十二月 ›`），格式与系统时钟一致；右侧「今天」一键回到当月
  - 点击弹窗外或按 Esc 关闭
- 40ms 级刷新：每秒检查时间，跨零点自动切换农历

## 依赖

运行依赖（Linux Mint 22.3 / Xfce 4.18 自带）：

- `libxfce4panel-2.0`、`libxfce4ui-2`、`libgtk-3`

编译依赖：

```bash
sudo apt install build-essential libxfce4panel-2.0-dev libxfce4ui-2-dev libxfce4util-dev libgtk-3-dev
```

## 编译安装

```bash
make
sudo make install
```

然后在面板空白处右键 → 「面板」→「添加新项目」→ 选择 **时钟（农历）**，或者用命令行：

```bash
xfconf-query -c xfce4-panel -p /plugins/plugin-9 -n -t string -s lunarcalendar
# 再把 9 加进你面板的 plugin-ids 数组并重启面板：xfce4-panel -r
```

卸载：

```bash
sudo make uninstall
```

## 已知实现细节

- 面板项结构与系统自带 clock 插件一致（`xfce_panel_create_toggle_button` + 垂直等高两行 vbox），保证两行文字的位置与行距相同
- 弹窗使用 `GtkWindow` + 手动定位（面板插件里 `GtkPopover` 不渲染）
- 导航按钮与日期格使用 `GtkEventBox`（该弹窗中 `GtkButton` 收不到点击）
- 弹窗显示后按实际尺寸再校正一次位置，避免超出屏幕边缘

## 致谢

- 农历算法与数据表移植自 [xueke114/cinnamon-lunar-calendar](https://github.com/xueke114/cinnamon-lunar-calendar)（位表压缩算法，1900–2100）
- 农历数据由 [lunar-javascript](https://github.com/6tail/lunar-javascript)（6tail, MIT）生成

## 许可证

GPL-2.0，见 [LICENSE](LICENSE)。
