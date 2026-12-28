# WLAN Demo 测试说明

在 [wlan_demo.c](wlan_demo.c) 中通过 `UNIR_WLAN_DEMO_CASE` 选择测试模式，每次编译只运行一种模式。

## 1. 选择模式

- **SoftAP（默认）**：保留 `UNIR_WLAN_SOFTAP_CASE`，模组会创建 Wi-Fi 热点。
- **STA**：将宏值改为 `UNIR_WLAN_STA_CASE`，把 `UNIR_WLAN_DEMO_STA_SSID` 和 `UNIR_WLAN_DEMO_STA_PASSWORD` 分别设为目标 Wi-Fi 的名称和密码。开放网络的密码填 `""`。

## 2. 编译和烧录

1. 在工程根目录执行 `unirtos-cli build`。首次编译前，先执行一次 `unirtos-cli env-setup`。
2. 将 `qos_build/release/unirtos_wlan_demos.ShortRange/` 下的固件烧录到 FCM665D 模组。
3. 打开串口终端，重启模组。切换模式或修改参数后需重新编译和烧录。

## 3. 验证连接

- **SoftAP**：串口出现 `SoftAP started` 后，用手机连接热点 `UniRTOS_AP`，默认密码为 `ChangeMe123`。串口出现 `SoftAP client connected` 表示手机已连接。
- **STA**：模组自动连接目标 Wi-Fi。串口先输出 `wlan connected, waiting for IP`，随后输出 `STA IP=...` 并显示路由器分配的 IP 地址，表示连接成功。
