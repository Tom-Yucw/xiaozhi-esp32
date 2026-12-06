#pragma once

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

    void DebugDumpLabelFonts(const char* tag);
    void RefreshFonts() override;

protected:
    void SetupUI() override; // 重写 UI 构建函数，在初始化时调用

private:
    lv_obj_t* chat_message_label_in_top_ = nullptr;   // 顶部中间聊天文字标签
    lv_obj_t* status_container_ = nullptr;            // 状态提示容器（status_label_ + notification_label_）
    lv_obj_t* tileview_ = nullptr;       // 可滑动页面容器

    void UI_Init();

    void init_top_bar();
    void init_tab_view();
    void init_notification_popup();

    void RefreshFontOnThemeChange();
};
