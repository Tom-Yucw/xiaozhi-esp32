# GUI 使用说明

## 功能概述

本显示界面包含两个主要页面：

### 第一页：灯控制（50% 屏幕高度）

显示 5 个圆形按钮，分别控制客厅、卧室、厨房、书房、阳台的灯光。

- **灯打开状态**：绿色背景 (#4caf50) + 发光效果 + 黄色闪电符号 (⚡)
- **灯关闭状态**：深色背景 (#37474f) + 灰色灯泡符号 (💡)

### 第二页：设置（40% 屏幕高度）

包含 WiFi 和 Server 两种设置模式：

#### WiFi 设置
1. 选择 WiFi 名称（点击 SSID 列表展开）
2. 输入密码
3. 点击"连接"按钮

#### Server 设置
- IP 地址输入框
- 端口号输入框
- 保存按钮

## 使用方法

### 灯控制

```cpp
// 打开第 1 个灯（客厅）
display.SetLight(0, true);

// 关闭第 2 个灯（卧室）
display.SetLight(1, false);

// 获取灯的状态
bool is_on = display.GetLightState(2);
```

### WiFi 设置

```cpp
// 启动 WiFi 设置界面
display.StartWifiSetup();

// 处理 SSID 选择
void CustomDisplay::OnSsidSelect(const char* ssid) {
    ESP_LOGI(TAG, "Selected: %s", ssid);
}

// 处理密码提交
void CustomDisplay::OnPasswordSubmit() {
    // 连接 WiFi
    esp_err_t err = esp_wifi_connect();
}
```

### Server 设置

```cpp
// 启动 Server 设置界面
display.StartServerSetup();

// 处理保存成功
void CustomDisplay::OnServerSaveSuccess() {
    ESP_LOGI(TAG, "Settings saved");
}
```

## 事件回调

需要在外部实现以下回调函数：

1. `AddWifiSetupCallbacks()` - WiFi 设置的事件处理
2. `OnSsidSelect(const char* ssid)` - SSID 选择回调
3. `OnPasswordSubmit()` - 密码提交回调
4. `OnConnectPress()` - 连接按钮点击回调
5. `OnSavePress()` - Server 保存按钮点击回调

## TODO

- [ ] 实现实际的灯控制接口调用
- [ ] 添加 WiFi 扫描功能
- [ ] 实现 SSID 下拉选择交互
- [ ] 添加密码输入框（支持字符输入）
- [ ] 实现 IP/端口验证逻辑
- [ ] 添加键盘事件处理
