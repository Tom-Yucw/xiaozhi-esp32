#pragma once

#include <array>
#include "display/lcd_display.h"
#include "lvgl.h"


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

    // Server 设置接口
    void OnServerSaveSuccess();

    void RefreshFonts() override;

    static void BottomEventCB(lv_event_t* e);
    static void InputEventCB(lv_event_t* e);
    static void ComboboxEventCB(lv_event_t* e);
    static void LightBtnEventCB(lv_event_t* e);

protected:
    void SetupUI() override; // 重写 UI 构建函数，在初始化时调用

private:
    // 用于按钮绑定事件
    struct LightButtonCtx {
        CustomDisplay* self = nullptr;
        lv_obj_t* icon = nullptr;
        std::string room;
        std::string name;
        int index = -1;
        int width = -1;
        int height = -1;
        int inter = -1;
        bool status = false;
    };

    struct LightHttpCtx {
        std::string url;
        std::string body;
    };

    enum InputId : uintptr_t {
        kInputPwd,
        kInputIp,
        kInputPort,
    };

    enum ComboxId : uintptr_t {
        kComboxSSID,
        kComboxRoom,
    };

    enum BottomId : uintptr_t {
        kBottomRoom,
        kBottomConn,
        kBottomScan,
        kBottomPort,
    };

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
    lv_obj_t* make_btn(lv_obj_t* parent, const char* name, BottomId id);
    lv_obj_t* make_combbox(lv_obj_t* parent, const char* items,ComboxId id);


    // 灯控制 UI
    static constexpr int maxLightCount = 20;   // 最多支持20个灯
    std::map<std::string, std::array<LightButtonCtx, maxLightCount>> light_ctx_{};  // 灯的上下文

    lv_obj_t* light_page_ = nullptr;
    void InitLightControls(lv_obj_t* tile);
    void OnLightToggle(int index);

    lv_obj_t* make_a_light_btn(LightButtonCtx& lbc);

    void init_room_zhuwei_lights();
    void init_room_shufang_lights();

    // 设置页签
    void reset_height_for_titleview(lv_obj_t* target, bool expand = true);
    void InitSettingControls(lv_obj_t* tile);

    // WiFi 设置 UI
    lv_obj_t* wifi_ssid_dropdown_ = nullptr;
    std::atomic<bool> wifi_scan_running_{false};
    void ShowScanningNotification();
    void HideScanningNotification();
    void StartWifiScan();

    std::string selected_ssid_;                       // 当前选中的 WiFi
    std::string wifi_password_;                       // WiFi 密码输入
    void init_wifi_settings(lv_obj_t* parent);
    void OnPasswordSubmit();
    void OnConnectPress();
    void AddWifiSetupCallbacks();

    // Server 设置 UI
    std::string server_ip_;                           // Server IP
    std::string server_port_;                         // Server 端口
    void init_server_settings(lv_obj_t* parent);
    void OnSavePress();

    // 房间设置
    std::string current_room_ = "书房";
    void init_room_settings(lv_obj_t* parent);
    void OnChangeRoom();
};
