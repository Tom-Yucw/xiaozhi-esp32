#pragma once

#include "display/lcd_display.h"
#include "lvgl.h"
#include <array>
// #include <memory>
// #include <string>
// #include <vector>
// #include <functional>

class CustomDisplay : public RgbLcdDisplay {
public:
    // 构造函数参数与 LcdDisplay 保持一致
    CustomDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
                  int width, int height, int offset_x, int offset_y,
                  bool mirror_x, bool mirror_y, bool swap_xy);

    // 重写基类的状态更新和聊天消息接口
    virtual ~CustomDisplay() = default;

    void SetStatus(const char* status) override;
    void SetChatMessage(const char* role, const char* content) override;
    bool SetEmotion(const char* emotion) override;
    void ClearChatMessages() override;

    // 灯控制接口
    void SetLight(int index, bool on);
    bool GetLightState(int index) const { return light_states_[index]; }

    // WiFi 设置接口
    std::vector<std::string> GetSavedSsidList() const { return saved_ssid_list_; }

    // Server 设置接口
    void OnServerSaveSuccess();

    void RefreshFonts() override;

    // 用于按钮绑定事件
    struct LightButtonCtx {
        CustomDisplay* display = nullptr;
        int index = -1;
    };

    static void ServerInputEventCb(lv_event_t* e);

protected:
    void SetupUI() override; // 重写 UI 构建函数，在初始化时调用

private:
    lv_obj_t* chat_message_label_in_top_ = nullptr;   // 顶部中间聊天消息标签
    lv_obj_t* status_container_ = nullptr;            // 状态提示容器（status_label_ + notification_popup_）
    lv_obj_t* tileview_ = nullptr;       // 可滑动页面容器

    lv_obj_t* key_board_ = nullptr;     // 键盘
    void init_key_board();

    void init_top_bar();
    void init_tab_view();
    void init_notification_popup();


    lv_obj_t* make_groupbox(lv_obj_t* parent, const char* name);
    lv_obj_t* make_btn(lv_obj_t* parent, const char* name,
                       lv_event_cb_t event_cb,
                       lv_event_code_t filter = LV_EVENT_CLICKED,
                       void* user_data = nullptr);


    // 灯控制 UI
    lv_obj_t* light_page_ = nullptr;                  // 第一页容器
    static constexpr int kLightCount = 5;
    std::array<lv_obj_t*, kLightCount> light_btns_{}; 
    std::array<LightButtonCtx, kLightCount> light_ctx_{};
    std::array<bool, kLightCount> light_states_{};
    std::array<lv_obj_t*, kLightCount> light_icons_{}; // 用来保存图标对象指针

    void InitLightControls(lv_obj_t* tile);
    void OnLightToggle(int index);


    // 设置页签
    void reset_height_for_titleview(lv_obj_t* target, bool expand = true);
    void InitSettingControls(lv_obj_t* tile);

    // WiFi 设置 UI
    std::vector<std::string> saved_ssid_list_;        // 已保存的 WiFi 列表
    std::string selected_ssid_;                       // 当前选中的 WiFi
    std::string wifi_password_;                       // WiFi 密码输入
    lv_obj_t* setting_page_ = nullptr;                // 第二页容器（设置页面）
    lv_obj_t* ssid_label_ = nullptr;                  // WiFi SSID 标签
    lv_obj_t* password_input_ = nullptr;              // 密码输入框
    lv_obj_t* connect_btn_ = nullptr;                 // 连接按钮
    lv_obj_t* ssid_list_container_ = nullptr;         // SSID 列表容器（模拟下拉框）

    lv_obj_t* wifi_group_   = nullptr;                // WiFi 分组容器
    lv_obj_t* wifi_section_ = nullptr;                // SSID 输入区域
    lv_obj_t* pwd_section_ = nullptr;                 // 密码输入区域

    void init_wifi_settings();
    void OnPasswordSubmit();
    void OnConnectPress();
    void AddWifiSetupCallbacks();

    // Server 设置 UI
    std::string server_ip_;                           // Server IP
    std::string server_port_;                         // Server 端口
    lv_obj_t* ip_input_ = nullptr;                    // IP 输入框
    lv_obj_t* port_input_ = nullptr;                  // 端口输入框
    lv_obj_t* save_btn_ = nullptr;                    // 保存按钮

    lv_obj_t* server_group_ = nullptr;                // Server 分组容器
    lv_obj_t* server_section_ = nullptr;              // Server 设置区域
    lv_obj_t* port_section_ = nullptr;                // Port 输入区域

    void init_server_settings();
    void OnSavePress();

    // 房间设置
    void init_room_settings();

};
