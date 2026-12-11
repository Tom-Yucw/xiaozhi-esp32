#include "gui.h"
#include "display/lcd_display.h"
#include "lvgl_theme.h"
#include <material_symbols.h>
#include <noto_emoji.h>
#include "config.h"

static const char* TAG = "CustomDisplay";

// 灯的名称配置 {"马桶", "浴室", "洗漱", "浴缸", "灯带"};
static constexpr int kLightCount = 5;   // 共5个灯
const static char* LIGHT_NAMES[] = {"马桶", "淋浴", "洗漱", "浴缸", "灯带"};

LV_IMG_DECLARE(light_on_image);
LV_IMG_DECLARE(light_off_image);
LV_FONT_DECLARE(light_names_font);

CustomDisplay::CustomDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
                             int width, int height, int offset_x, int offset_y,
                             bool mirror_x, bool mirror_y, bool swap_xy)
    : RgbLcdDisplay(panel_io, panel, width, height, offset_x, offset_y, mirror_x, mirror_y, swap_xy) {
        
    // 初始化 5 个灯的状态为关闭
    for (int i = 0; i < kLightCount; ++i) {
        light_ctx_[i].display = this;
        light_ctx_[i].index = i;
    }
}

static const lv_font_t* ResolveFont(LvglTheme* theme) {
    if (theme == nullptr || theme->text_font() == nullptr) {
        return &lv_font_montserrat_14;
    }
    const lv_font_t* f = theme->text_font()->font();
    if (f == nullptr || f->get_glyph_dsc == nullptr || f->get_glyph_bitmap == nullptr || f->line_height <= 0) {
        return &lv_font_montserrat_14;
    }
    return f;
}

void CustomDisplay::RefreshFonts() {
    DisplayLockGuard lock(this);

    LvglTheme* theme = static_cast<LvglTheme*>(current_theme_);
    const lv_font_t* new_font = ResolveFont(theme);

    auto rebind = [&](lv_obj_t* label) {
        if (label) { lv_obj_set_style_text_font(label, new_font, 0); }
    };

    rebind(emoji_label_);
    rebind(chat_message_label_in_top_);
    rebind(status_label_);
    rebind(battery_label_);
    rebind(network_label_);
    rebind(notification_label_);
}


void CustomDisplay::init_top_bar() {
    if (top_bar_ == nullptr) return;

    // ===== top_bar_ 基础：横向 flex，垂直居中 =====
    lv_obj_set_flex_flow(top_bar_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top_bar_,
                          LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(top_bar_, 4, 0);
    lv_obj_set_style_pad_column(top_bar_, 6, 0);
    lv_obj_set_style_radius(top_bar_, 0, 0);
    lv_obj_set_style_clip_corner(top_bar_, false, 0);

    // ========== 左侧：emoji ==========
    if (emoji_image_ != nullptr) {
        // 1. 创建一个 48x48 的透明遮罩容器
        lv_obj_t* emoji_mask = lv_obj_create(top_bar_);
        lv_obj_set_size(emoji_mask, 48, 48);
        lv_obj_set_style_bg_opa(emoji_mask, LV_OPA_TRANSP, 0); // 背景透明
        lv_obj_set_style_border_width(emoji_mask, 0, 0);
        lv_obj_set_style_pad_all(emoji_mask, 0, 0);
        
        // 2. 把遮罩容器变成完美的圆形，并开启裁剪
        lv_obj_set_style_radius(emoji_mask, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_clip_corner(emoji_mask, true, 0);
        lv_obj_clear_flag(emoji_mask, LV_OBJ_FLAG_SCROLLABLE); // 防止触摸时内部图片被滑动

        // 3. 把 emoji_image_ 塞进遮罩里
        lv_obj_set_parent(emoji_image_, emoji_mask);
        lv_obj_set_size(emoji_image_, 48, 48);
        lv_obj_center(emoji_image_); // 居中显示

        lv_obj_add_flag(emoji_image_, LV_OBJ_FLAG_HIDDEN);
    }
    if (emoji_label_ != nullptr) {
        lv_obj_set_parent(emoji_label_, top_bar_);
        lv_obj_add_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);
    }

    // ========== 中间：文字区（flex_grow=1 → 撑开剩余空间） ==========
    lv_obj_t* mid_container = lv_obj_create(top_bar_);
    lv_obj_set_size(mid_container, 0, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(mid_container, 1);
    lv_obj_set_style_bg_opa(mid_container, LV_OPA_TRANSP, 0);   // 透明，让主题背景透出
    lv_obj_set_style_border_width(mid_container, 0, 0);
    lv_obj_set_style_pad_all(mid_container, 0, 0);
    lv_obj_set_style_radius(mid_container, 0, 0);
    lv_obj_set_style_clip_corner(mid_container, false, 0);
    lv_obj_set_flex_flow(mid_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(mid_container,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    if (status_label_ != nullptr) {
        lv_obj_set_parent(status_label_, mid_container);
        lv_obj_set_style_bg_opa(status_label_, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(status_label_, 0, 0);
        lv_obj_set_style_shadow_width(status_label_, 0, 0);
        lv_label_set_text(status_label_, "");
        lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
    }

    chat_message_label_in_top_ = lv_label_create(mid_container);
    lv_label_set_long_mode(chat_message_label_in_top_, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_width(chat_message_label_in_top_, LV_PCT(100));
    lv_obj_set_style_text_align(chat_message_label_in_top_, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(chat_message_label_in_top_, &lv_font_montserrat_14, 0);
    lv_label_set_text(chat_message_label_in_top_, "");
    lv_obj_add_flag(chat_message_label_in_top_, LV_OBJ_FLAG_HIDDEN);

    // ========== 右侧：电池 + WiFi ==========
    lv_obj_t* right_status_container = lv_obj_create(top_bar_);
    lv_obj_set_size(right_status_container, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(right_status_container, LV_OPA_TRANSP, 0);   // 透明
    lv_obj_set_style_border_width(right_status_container, 0, 0);
    lv_obj_set_style_pad_all(right_status_container, 0, 0);
    lv_obj_set_style_radius(right_status_container, 0, 0);
    lv_obj_set_style_clip_corner(right_status_container, false, 0);
    lv_obj_set_flex_flow(right_status_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(right_status_container,
                          LV_FLEX_ALIGN_END,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(right_status_container, 4, 0);

    if (battery_label_ != nullptr) {
        lv_obj_set_parent(battery_label_, right_status_container);
        lv_label_set_text(battery_label_, "");
        lv_obj_set_style_text_font(battery_label_, &lv_font_montserrat_14, 0);
    }
    if (network_label_ != nullptr) {
        lv_obj_set_parent(network_label_, right_status_container);
        lv_label_set_text(network_label_, "");
        lv_obj_set_style_text_font(network_label_, &lv_font_montserrat_14, 0);
    }
}

void CustomDisplay::init_tab_view() {
    // TileView
    tileview_ = lv_tileview_create(container_);
    lv_obj_set_size(tileview_, lv_pct(100), lv_pct(100));
    lv_obj_align(tileview_, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(tileview_, LV_OPA_TRANSP, 0);   // 透明，让 container 背景透出
    lv_obj_set_style_border_width(tileview_, 0, 0);
    lv_obj_set_style_pad_all(tileview_, 0, 0);

    // lv_obj_t* tile1 = lv_tileview_add_tile(tileview_, 0, 0, LV_DIR_RIGHT);
    // lv_obj_set_style_bg_opa(tile1, LV_OPA_TRANSP, 0);
    // lv_obj_set_style_border_width(tile1, 0, 0);

    // lv_obj_t* emoji_placeholder = lv_label_create(tile1);
    // lv_label_set_text(emoji_placeholder, LV_SYMBOL_HOME);
    // lv_obj_set_style_text_font(emoji_placeholder, &lv_font_montserrat_14, 0);
    // lv_obj_center(emoji_placeholder);

    // lv_obj_t* tile2 = lv_tileview_add_tile(tileview_, 1, 0, LV_DIR_LEFT);
    // lv_obj_set_style_bg_opa(tile2, LV_OPA_TRANSP, 0);
    // lv_obj_t* page2_label = lv_label_create(tile2);
    // lv_label_set_text(page2_label, "第二页");
    // lv_obj_center(page2_label);


    // ========== 第一页：灯控制（5 个按钮）==========
    lv_obj_t* tile1 = lv_tileview_add_tile(tileview_, 0, 0, LV_DIR_RIGHT);
    lv_obj_set_style_border_width(tile1, 0, 0);
    lv_obj_set_style_bg_opa(tile1, LV_OPA_TRANSP, 0);

    light_page_ = lv_obj_create(tile1);
    lv_obj_set_size(light_page_, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(light_page_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(light_page_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(light_page_, 20, 0);
    lv_obj_set_style_bg_color(light_page_, lv_color_hex(0x1a1a2e), 0);
    lv_obj_set_style_bg_opa(light_page_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(light_page_, 0, 0);

    InitLightControls();


    // ========== 第二页：设置（WiFi + Server）==========
    lv_obj_t* tile2 = lv_tileview_add_tile(tileview_, 1, 0, LV_DIR_LEFT);
    lv_obj_set_style_border_width(tile2, 0, 0);
    lv_obj_set_style_bg_opa(tile2, LV_OPA_TRANSP, 0);

    wifi_page_ = lv_obj_create(tile2);
    lv_obj_set_size(wifi_page_, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(wifi_page_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(wifi_page_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(wifi_page_, 15, 0);
    lv_obj_set_style_bg_color(wifi_page_, lv_color_hex(0x16213e), 0);
    lv_obj_set_style_bg_opa(wifi_page_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(wifi_page_, 0, 0);

    // WiFi 设置区域
    lv_obj_t* wifi_section = lv_obj_create(wifi_page_);
    lv_obj_set_size(wifi_section, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(wifi_section, lv_color_hex(0x0f3460), 0);
    lv_obj_set_style_border_width(wifi_section, 2, 0);
    lv_obj_set_style_radius(wifi_section, 10, 0);
    lv_obj_set_flex_flow(wifi_section, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wifi_section, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(wifi_section, 10, 0);

    // WiFi 标题
    lv_obj_t* wifi_title = lv_label_create(wifi_section);
    lv_label_set_text(wifi_title, "WiFi 设置");
    lv_obj_set_style_text_color(wifi_title, lv_color_hex(0x4db6ac), 0);
    lv_obj_set_style_text_font(wifi_title, &lv_font_montserrat_14, 0);

    // SSID 标签
    ssid_label_ = lv_label_create(wifi_section);
    lv_label_set_text(ssid_label_, "选择 WiFi:");
    lv_obj_set_width(ssid_label_, 70);
    lv_obj_set_style_text_color(ssid_label_, lv_color_hex(0xffffff), 0);

    // 创建 SSID 列表容器（模拟下拉框）
    ssid_list_container_ = lv_obj_create(wifi_page_);
    lv_obj_add_flag(ssid_list_container_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(ssid_list_container_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(ssid_list_container_, lv_color_hex(0x1b263b), 0);
    lv_obj_set_style_border_width(ssid_list_container_, 1, 0);
    lv_obj_set_style_radius(ssid_list_container_, 5, 0);
    lv_obj_set_flex_flow(ssid_list_container_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ssid_list_container_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(ssid_list_container_, 5, 0);

    // 密码输入区域（初始隐藏）
    pwd_section_ = lv_obj_create(wifi_page_);
    lv_obj_add_flag(pwd_section_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(pwd_section_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(pwd_section_, lv_color_hex(0x0f3460), 0);
    lv_obj_set_style_border_width(pwd_section_, 2, 0);
    lv_obj_set_style_radius(pwd_section_, 10, 0);
    lv_obj_set_flex_flow(pwd_section_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pwd_section_, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(pwd_section_, 10, 0);

    // 密码标签
    lv_obj_t* pwd_label = lv_label_create(pwd_section_);
    lv_label_set_text(pwd_label, "密码:");
    lv_obj_set_style_text_color(pwd_label, lv_color_hex(0xffffff), 0);

    // 密码输入框（用文本显示）
    password_input_ = lv_label_create(pwd_section_);
    lv_label_set_text(password_input_, "请输入密码...");
    lv_obj_set_style_text_color(password_input_, lv_color_hex(0xffff00), 0);

    // 连接按钮（初始隐藏）
    connect_btn_ = lv_obj_create(wifi_page_);
    lv_obj_add_flag(connect_btn_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(connect_btn_, 100, 40);
    lv_obj_add_flag(connect_btn_, LV_OBJ_FLAG_CLICKABLE);
    // Set user_data to this pointer for event callback
    lv_obj_set_user_data(connect_btn_, this);
    lv_obj_add_event_cb(connect_btn_, [](lv_event_t* event) {
        auto* display = static_cast<CustomDisplay*>(lv_event_get_user_data(event));
        if (display != nullptr) {
            display->OnConnectPress();
        }
    }, LV_EVENT_CLICKED, this);
    lv_obj_set_style_bg_color(connect_btn_, lv_color_hex(0xff6b6b), 0);
    lv_obj_set_style_border_width(connect_btn_, 0, 0);
    lv_obj_set_style_radius(connect_btn_, 5, 0);

    // 创建子 label 来显示文字
    lv_obj_t* connect_label = lv_label_create(connect_btn_);
    lv_label_set_text(connect_label, "Connect");
    lv_obj_set_style_text_color(connect_label, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(connect_label, &lv_font_montserrat_14, 0);
    lv_obj_center(connect_label);

    // Server 设置区域（初始隐藏）
    server_section_ = lv_obj_create(wifi_page_);
    lv_obj_add_flag(server_section_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(server_section_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(server_section_, lv_color_hex(0x0f3460), 0);
    lv_obj_set_style_border_width(server_section_, 2, 0);
    lv_obj_set_style_radius(server_section_, 10, 0);
    lv_obj_set_flex_flow(server_section_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(server_section_, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(server_section_, 10, 0);

    // Server 标题
    lv_obj_t* server_title = lv_label_create(server_section_);
    lv_label_set_text(server_title, "Server");
    lv_obj_set_style_text_color(server_title, lv_color_hex(0x4db6ac), 0);

    // IP 输入框容器
    ip_input_ = lv_label_create(server_section_);
    lv_label_set_text(ip_input_, "192.168.1.100");
    lv_obj_set_style_text_color(ip_input_, lv_color_hex(0xffffff), 0);

    // 端口输入框容器
    port_input_ = lv_label_create(server_section_);
    lv_label_set_text(port_input_, "8080");
    lv_obj_set_style_text_color(port_input_, lv_color_hex(0xffffff), 0);

    // Server 保存按钮（初始隐藏）
    save_btn_ = lv_obj_create(wifi_page_);
    lv_obj_add_flag(save_btn_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(save_btn_, 100, 40);
    lv_obj_add_flag(save_btn_, LV_OBJ_FLAG_CLICKABLE);
    // Set user_data to this pointer for event callback
    lv_obj_set_user_data(save_btn_, this);
    lv_obj_add_event_cb(save_btn_, [](lv_event_t* event) {
        auto* display = static_cast<CustomDisplay*>(lv_event_get_user_data(event));
        if (display != nullptr) {
            display->OnSavePress();
        }
    }, LV_EVENT_CLICKED, this);
    lv_obj_set_style_bg_color(save_btn_, lv_color_hex(0x2196f3), 0);
    lv_obj_set_style_border_width(save_btn_, 0, 0);
    lv_obj_set_style_radius(save_btn_, 5, 0);

    // 创建子 label 来显示文字
    lv_obj_t* save_label = lv_label_create(save_btn_);
    lv_label_set_text(save_label, "Save");
    lv_obj_set_style_text_color(save_label, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(save_label, &lv_font_montserrat_14, 0);
    lv_obj_center(save_label);

    // 添加事件回调（需要外部传入）
    AddWifiSetupCallbacks();
}


void CustomDisplay::InitLightControls() {
    if (light_page_ == nullptr) return;
    lv_obj_clean(light_page_);

    // 1. 页面整体 Flex 布局：横向排列，允许换行
    lv_obj_set_flex_flow(light_page_, LV_FLEX_FLOW_ROW_WRAP);
    // 水平方向两端/均匀对齐，垂直方向靠上对齐，交叉轴居中
    lv_obj_set_flex_align(light_page_, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    
    // 页面内边距和行间距
    lv_obj_set_style_pad_left(light_page_, 10, 0); 
    lv_obj_set_style_pad_right(light_page_, 10, 0); 
    lv_obj_set_style_pad_top(light_page_, 70, 0); // 单独把顶部 padding 调大
    lv_obj_set_style_pad_row(light_page_, 16, 0); // 行间距
    
    lv_obj_set_style_bg_color(light_page_, lv_color_hex(0x1a1a2e), 0);
    lv_obj_set_style_bg_opa(light_page_, LV_OPA_COVER, 0);

    for (int i = 0; i < kLightCount; i++) {
        // 2. 创建普通按钮
        lv_obj_t* btn = lv_button_create(light_page_);
        
        // 根据索引设置宽度：前4个占位一半，第5个占满整行
        if (i < 4) {
            lv_obj_set_width(btn, LV_PCT(46)); // 占据父容器宽度的46%
        } else {
            lv_obj_set_width(btn, DISPLAY_WIDTH - 40); // 最后一行占满全宽
        }
        lv_obj_set_height(btn, 120); // 给固定高度即可(大于图标高度108)
        
        // 3. 按钮内部 Flex 布局：左图标，右文字
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        // 给按钮内部一点内边距
        lv_obj_set_style_pad_all(btn, 10, 0); 
        
        // 3.1 默认状态：背景透明，去掉边框和阴影
        auto sel = (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_DEFAULT;
        lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, sel);
        lv_obj_set_style_border_width(btn, 2, sel);
        lv_obj_set_style_shadow_width(btn, 2, sel);
        lv_obj_set_style_border_color(btn, lv_color_hex(0x3f3f4a), LV_PART_MAIN);
        lv_obj_set_style_radius(btn, 10, sel); // 保持圆角

        // 3.2 选中（灯亮）状态：保持背景色
        sel = (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_CHECKED;
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, sel);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x7f7f7a), sel);

        // 3.3 按下反馈（可选）：按住时颜色更深一点
        sel = (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_PRESSED;
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, sel);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x5f5f5a), sel);

        // 让按钮支持 CHECKED 状态
        lv_obj_add_flag(btn, LV_OBJ_FLAG_CHECKABLE);
        // 根据当前灯状态初始化 CHECKED
        if (light_states_[i]) { lv_obj_add_state(btn, LV_STATE_CHECKED); }

        // 4. 图片在左
        lv_obj_t* icon = lv_image_create(btn);
        // 根据状态判断初始加载哪张图
        lv_image_set_src(icon, light_states_[i] ? &light_on_image : &light_off_image);
        // 注：你的图片尺寸是 48x77，这里不需要强行修改大小，维持原样即可。
        
        // 5. 文字在右
        lv_obj_t* name_label = lv_label_create(btn);
        lv_label_set_text(name_label, LIGHT_NAMES[i]);
        lv_obj_set_style_text_font(name_label, &light_names_font, 0);
        lv_obj_set_style_text_color(name_label, lv_color_white(), 0);

        // 给文字和图标之间留一点间距：最后一排空隙更大一些
        lv_obj_set_style_pad_left(name_label, (i == 4) ? 80 : 20, 0); 

        // 保存引用
        light_btns_[i] = btn;
        light_icons_[i] = icon; // 保存图标引用供后续切换

        // 6. 事件回调
        lv_obj_add_event_cb(btn, [](lv_event_t* event) {
            auto* ctx = static_cast<CustomDisplay::LightButtonCtx*>(lv_event_get_user_data(event));
            if (ctx == nullptr || ctx->display == nullptr) return;

            int idx = ctx->index;
            // 切换状态
            bool new_state = !ctx->display->light_states_[idx];
            ctx->display->SetLight(idx, new_state);

            // 手动更新图片
            lv_image_set_src(ctx->display->light_icons_[idx], new_state ? &light_on_image : &light_off_image);
            
        }, LV_EVENT_CLICKED, &light_ctx_[i]);
    }
}

void CustomDisplay::OnLightToggle(int index) {
    if (index < 0 || index >= kLightCount) return;

    bool new_state = !light_states_[index];
    SetLight(index, new_state);
}

void CustomDisplay::SetLight(int index, bool on) {
    if (index < 0 || index >= kLightCount) return;

    // 更新内部状态
    light_states_[index] = on;

    // TODO: 这里应该调用实际的灯控制接口
    ESP_LOGI(TAG, "Light %d set to %s", index + 1, on ? "ON" : "OFF");
}

void CustomDisplay::StartWifiSetup() {
    if (wifi_setup_active_) return;
    wifi_setup_active_ = true;
    StartWifiSetupUI();
}

void CustomDisplay::OnWifiConnectResult(bool success) {
    ESP_LOGI(TAG, "WiFi connect result: %s", success ? "success" : "failed");
    // TODO: 处理连接结果
}

void CustomDisplay::StartServerSetup() {
    if (server_setup_active_) return;
    server_setup_active_ = true;
    StartServerSetupUI();
}

void CustomDisplay::OnServerSaveSuccess() {
    ESP_LOGI(TAG, "Server settings saved successfully");
    // TODO: 处理保存成功
}

void CustomDisplay::StartWifiSetupUI() {
    DisplayLockGuard lock(this);

    if (wifi_page_ == nullptr) return;

    // 清空 WiFi 页面
    lv_obj_clean(wifi_page_);

    // 设置布局
    lv_obj_set_flex_flow(wifi_page_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(wifi_page_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(wifi_page_, 15, 0);
    lv_obj_set_style_bg_color(wifi_page_, lv_color_hex(0x16213e), 0);
    lv_obj_set_style_bg_opa(wifi_page_, LV_OPA_COVER, 0);

    // WiFi 标题
    lv_obj_t* title = lv_label_create(wifi_page_);
    lv_label_set_text(title, "WiFi 设置");
    lv_obj_set_style_text_color(title, lv_color_hex(0x4db6ac), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);

    // SSID 选择区域
    lv_obj_t* ssid_section = lv_obj_create(wifi_page_);
    lv_obj_set_size(ssid_section, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(ssid_section, lv_color_hex(0x0f3460), 0);
    lv_obj_set_style_border_width(ssid_section, 2, 0);
    lv_obj_set_style_radius(ssid_section, 10, 0);
    lv_obj_set_flex_flow(ssid_section, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ssid_section, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(ssid_section, 10, 0);

    // SSID 标签
    ssid_label_ = lv_label_create(ssid_section);
    lv_label_set_text(ssid_label_, "选择 WiFi:");
    lv_obj_set_width(ssid_label_, 70);
    lv_obj_set_style_text_color(ssid_label_, lv_color_hex(0xffffff), 0);

    // 创建可滚动的 SSID 列表容器（模拟下拉框）
    ssid_list_container_ = lv_obj_create(wifi_page_);
    lv_obj_add_flag(ssid_list_container_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(ssid_list_container_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(ssid_list_container_, lv_color_hex(0x1b263b), 0);
    lv_obj_set_style_border_width(ssid_list_container_, 1, 0);
    lv_obj_set_style_radius(ssid_list_container_, 5, 0);
    lv_obj_set_flex_flow(ssid_list_container_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ssid_list_container_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(ssid_list_container_, 5, 0);

    // 密码输入区域（初始隐藏）
    pwd_section_ = lv_obj_create(wifi_page_);
    lv_obj_add_flag(pwd_section_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(pwd_section_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(pwd_section_, lv_color_hex(0x0f3460), 0);
    lv_obj_set_style_border_width(pwd_section_, 2, 0);
    lv_obj_set_style_radius(pwd_section_, 10, 0);
    lv_obj_set_flex_flow(pwd_section_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pwd_section_, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(pwd_section_, 10, 0);

    // 密码标签
    lv_obj_t* pwd_label = lv_label_create(pwd_section_);
    lv_label_set_text(pwd_label, "密码:");
    lv_obj_set_style_text_color(pwd_label, lv_color_hex(0xffffff), 0);

    // 密码输入框（用文本显示）
    password_input_ = lv_label_create(pwd_section_);
    lv_label_set_text(password_input_, "请输入密码...");
    lv_obj_set_style_text_color(password_input_, lv_color_hex(0xffff00), 0);

    // 连接按钮（初始隐藏）
    connect_btn_ = lv_obj_create(wifi_page_);
    lv_obj_add_flag(connect_btn_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(connect_btn_, 100, 40);
    lv_obj_add_flag(connect_btn_, LV_OBJ_FLAG_CLICKABLE);
    // Set user_data to this pointer for event callback
    lv_obj_set_user_data(connect_btn_, this);
    lv_obj_add_event_cb(connect_btn_, []( _lv_event_t* e) {
        auto* display = static_cast<CustomDisplay*>(lv_event_get_user_data(e));
        if (display != nullptr) {
            display->OnConnectPress();
        }
    }, LV_EVENT_CLICKED, this);
    lv_obj_set_style_bg_color(connect_btn_, lv_color_hex(0xff6b6b), 0);
    lv_obj_set_style_border_width(connect_btn_, 0, 0);
    lv_obj_set_style_radius(connect_btn_, 5, 0);
    lv_obj_t* connect_label = lv_label_create(connect_btn_);
    lv_label_set_text(connect_label, "Connect");
    lv_obj_set_style_text_color(connect_label, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(connect_label, &lv_font_montserrat_14, 0);
    lv_obj_center(connect_label);

    // Server 设置区域（初始隐藏）
    server_section_ = lv_obj_create(wifi_page_);
    lv_obj_add_flag(server_section_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(server_section_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(server_section_, lv_color_hex(0x0f3460), 0);
    lv_obj_set_style_border_width(server_section_, 2, 0);
    lv_obj_set_style_radius(server_section_, 10, 0);
    lv_obj_set_flex_flow(server_section_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(server_section_, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(server_section_, 10, 0);

    // Server 标题
    lv_obj_t* server_title = lv_label_create(server_section_);
    lv_label_set_text(server_title, "Server");
    lv_obj_set_style_text_color(server_title, lv_color_hex(0x4db6ac), 0);

    // IP 输入框容器
    ip_input_ = lv_label_create(server_section_);
    lv_label_set_text(ip_input_, "192.168.1.100");
    lv_obj_set_style_text_color(ip_input_, lv_color_hex(0xffffff), 0);

    // 端口输入框容器
    port_input_ = lv_label_create(server_section_);
    lv_label_set_text(port_input_, "8080");
    lv_obj_set_style_text_color(port_input_, lv_color_hex(0xffffff), 0);

    // Server 保存按钮（初始隐藏）
    save_btn_ = lv_obj_create(wifi_page_);
    lv_obj_add_flag(save_btn_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(save_btn_, 100, 40);
    lv_obj_add_flag(save_btn_, LV_OBJ_FLAG_CLICKABLE);
    // Set user_data to this pointer for event callback
    lv_obj_set_user_data(save_btn_, this);
    lv_obj_add_event_cb(save_btn_, []( _lv_event_t* e) {
        auto* display = static_cast<CustomDisplay*>(lv_event_get_user_data(e));
        if (display != nullptr) {
            display->OnSavePress();
        }
    }, LV_EVENT_CLICKED, this);
    lv_obj_set_style_bg_color(save_btn_, lv_color_hex(0x2196f3), 0);
    lv_obj_set_style_border_width(save_btn_, 0, 0);
    lv_obj_set_style_radius(save_btn_, 5, 0);
    lv_obj_t* save_label = lv_label_create(save_btn_);
    lv_label_set_text(save_label, "Save");
    lv_obj_set_style_text_color(save_label, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(save_label, &lv_font_montserrat_14, 0);
    lv_obj_center(save_label);

    // 添加事件回调（需要外部传入）
    AddWifiSetupCallbacks();
}

void CustomDisplay::AddWifiSetupCallbacks() {
    // TODO: 添加键盘/触摸事件处理
    // 这里需要在外部实现具体的交互逻辑
}

void CustomDisplay::RedrawWifiInput() {
    DisplayLockGuard lock(this);
    if (wifi_page_ == nullptr) return;

    // TODO: 重新绘制 WiFi 输入界面
}

void CustomDisplay::OnSsidSelect(const char* ssid) {
    ESP_LOGI(TAG, "Selected WiFi: %s", ssid);
    selected_ssid_ = ssid;

    // 显示密码输入区域，隐藏 SSID 列表
    lv_obj_add_flag(ssid_list_container_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(pwd_section_, LV_OBJ_FLAG_HIDDEN);
}

void CustomDisplay::OnPasswordSubmit() {
    ESP_LOGI(TAG, "WiFi password submitted: %s", wifi_password_.c_str());
    // TODO: 提交密码并连接
}

void CustomDisplay::OnConnectPress() {
    ESP_LOGI(TAG, "Connect button pressed");
    OnPasswordSubmit();
}

void CustomDisplay::StartServerSetupUI() {
    DisplayLockGuard lock(this);

    if (wifi_page_ == nullptr) return;

    // 显示 Server 设置区域，隐藏其他区域
    lv_obj_add_flag(ssid_list_container_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(pwd_section_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(server_section_, LV_OBJ_FLAG_HIDDEN);

    // TODO: 实现完整的 Server 设置 UI
}

void CustomDisplay::RedrawServerInput() {
    DisplayLockGuard lock(this);
    if (wifi_page_ == nullptr) return;

    // TODO: 重新绘制 Server 输入界面
}

void CustomDisplay::OnIpChange() {
    ESP_LOGI(TAG, "IP changed");
}

void CustomDisplay::OnPortChange() {
    ESP_LOGI(TAG, "Port changed");
}

void CustomDisplay::OnSavePress() {
    ESP_LOGI(TAG, "Save button pressed");
    OnServerSaveSuccess();
}


void CustomDisplay::init_notification_popup() {
    if (notification_label_ == nullptr) return;

    // ✅ reparent 到顶层 container_，脱离 bottom bar 的 flex 布局
    lv_obj_set_parent(notification_label_, container_);

    // ✅ 屏幕居中
    lv_obj_align(notification_label_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_size(notification_label_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);

    // ✅ 弹窗样式：半透明黑底 + 圆角 + 内边距
    lv_obj_set_style_bg_color(notification_label_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(notification_label_, LV_OPA_80, 0);
    lv_obj_set_style_radius(notification_label_, 16, 0);
    lv_obj_set_style_pad_all(notification_label_, 20, 0);
    lv_obj_set_style_border_width(notification_label_, 0, 0);
    lv_obj_set_style_shadow_width(notification_label_, 0, 0);
    lv_obj_set_style_text_color(notification_label_, lv_color_white(), 0);
    lv_obj_set_style_text_align(notification_label_, LV_TEXT_ALIGN_CENTER, 0);

    const lv_font_t* font = ResolveFont(static_cast<LvglTheme*>(current_theme_));
    lv_obj_set_style_text_font(notification_label_, font, 0);

    lv_obj_add_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(notification_label_);
}

void CustomDisplay::SetupUI() {
    if (setup_ui_called_) {
        ESP_LOGW(TAG, "SetupUI() called multiple times, skipping duplicate call");
        return;
    }
    // setup_ui_called_ = true; // 防止递归调用

    RgbLcdDisplay::SetupUI();
    DisplayLockGuard lock(this);

    init_top_bar();
    init_tab_view();
    init_notification_popup();
}

void CustomDisplay::SetStatus(const char* status) {
    if (status == nullptr) {
        return;
    }
    if (status_label_ == nullptr) {
        ESP_LOGW(TAG, "SetStatus: status_label_ is nullptr, status='%s'", status);
        return;
    }
    ESP_LOGI(TAG, "SetStatus: '%s'", status);

    DisplayLockGuard lock(this);

    if (status[0] == '\0') {
        lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_set_size(status_label_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(status_label_, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(status_label_, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(status_label_, 0, 0);
        lv_label_set_text(status_label_, status);
        lv_obj_remove_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(status_label_);

        if (chat_message_label_in_top_ != nullptr) {
            lv_label_set_text(chat_message_label_in_top_, "");
            lv_obj_add_flag(chat_message_label_in_top_, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void CustomDisplay::SetChatMessage(const char* role, const char* content) {
    if (chat_message_label_in_top_ == nullptr) {
        return;
    }
    if (role == nullptr || strcmp(role, "system") == 0) {
        return;
    }
    const char* text = (content != nullptr) ? content : "";

    DisplayLockGuard lock(this);

    if (status_label_ != nullptr) { lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN); }

    lv_label_set_text(chat_message_label_in_top_, text);
    lv_obj_set_style_text_color(chat_message_label_in_top_, lv_color_white(), 0);
    lv_obj_remove_flag(chat_message_label_in_top_, LV_OBJ_FLAG_HIDDEN);

    ESP_LOGI(TAG, "SetChatMessage: '%s'", text);
}

bool CustomDisplay::SetEmotion(const char* emotion) {
    if (emoji_label_ == nullptr && emoji_image_ == nullptr) {
        return false;
    }
    if (emotion == nullptr) {
        return false;
    }

    auto* lvgl_theme = static_cast<LvglTheme*>(current_theme_);
    if (lvgl_theme == nullptr) {
        ESP_LOGE(TAG, "SetEmotion: current_theme_ is nullptr");
        return false;
    }

    auto emoji_collection = lvgl_theme->emoji_collection();
    auto image = (emoji_collection != nullptr) ? emoji_collection->GetEmojiImage(emotion) : nullptr;
    ESP_LOGI(TAG, "SetEmotion: '%s' -> image=%p", emotion, image);

    if (image == nullptr) {
        const char* utf8 = noto_emoji_get_utf8(emotion);
        const lv_font_t* emotion_font = nullptr;

        if (utf8 != nullptr && lvgl_theme->emoji_font() != nullptr) {
            emotion_font = lvgl_theme->emoji_font()->font();
        }
        if (utf8 == nullptr) {
            utf8 = material_symbols_get_utf8(emotion);
            if (lvgl_theme->large_icon_font() != nullptr) {
                emotion_font = lvgl_theme->large_icon_font()->font();
            }
        }

        if (utf8 == nullptr || emotion_font == nullptr) {
            ESP_LOGW(TAG, "SetEmotion: cannot resolve emoji '%s' (utf8=%p font=%p)",
                     emotion, utf8, emotion_font);
            return false;
        }

        DisplayLockGuard lock(this);
        if (emoji_label_ != nullptr) {
            if (emoji_image_ != nullptr) {
                lv_obj_add_flag(emoji_image_, LV_OBJ_FLAG_HIDDEN);   // ★ 显示字体时隐藏 image
            }

            lv_obj_set_style_text_font(emoji_label_, emotion_font, 0);
            lv_label_set_text(emoji_label_, utf8);
            lv_obj_remove_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);
            return true;
        }
        return false;
    }

    DisplayLockGuard lock(this);

    if (image->IsGif()) {
        if (emoji_image_ == nullptr) {
            ESP_LOGW(TAG, "SetEmotion: emoji_image_ is nullptr, cannot show GIF");
            return false;
        }

        gif_controller_ = std::make_unique<LvglGif>(image->image_dsc());
        if (gif_controller_ == nullptr || !gif_controller_->IsLoaded()) {
            gif_controller_.reset();
            return false;
        }

        gif_controller_->SetFrameCallback([this]() {
            if (emoji_image_ != nullptr && gif_controller_ != nullptr) {
                lv_image_set_src(emoji_image_, gif_controller_->image_dsc());
            }
        });

        if (emoji_label_ != nullptr) {
            lv_obj_add_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);
        }

        lv_image_set_src(emoji_image_, gif_controller_->image_dsc());
        gif_controller_->Start();

        if (chat_message_label_in_top_ != nullptr) {
            lv_label_set_text(chat_message_label_in_top_, "");
        }
        if (status_label_ != nullptr) {
            lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
        }
        return true;
    } else {
        if (emoji_image_ == nullptr) {
            ESP_LOGW(TAG, "SetEmotion: emoji_image_ is nullptr, cannot show image");
            return false;
        }
        if (emoji_label_ != nullptr) {
            lv_obj_add_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);   // ★ 显示图片时隐藏 label
        }
        if (chat_message_label_in_top_ != nullptr) {
            lv_label_set_text(chat_message_label_in_top_, "");
        }
        if (status_label_ != nullptr) {
            lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
        }
        lv_image_set_src(emoji_image_, image->image_dsc());
        lv_obj_remove_flag(emoji_image_, LV_OBJ_FLAG_HIDDEN);
        return true;
    }
}

void CustomDisplay::ClearChatMessages() {
    DisplayLockGuard lock(this);

    if (chat_message_label_in_top_ != nullptr) {
        lv_label_set_text(chat_message_label_in_top_, "");
    }
}

void CustomDisplay::DebugDumpLabelFonts(const char* tag) {
    auto dump_font = [tag](const char* name, lv_obj_t* obj) {
        if (!obj) { ESP_LOGI(tag, "  %s: obj=NULL", name); return; }
        const lv_font_t* f = lv_obj_get_style_text_font(obj, LV_PART_MAIN);
        ESP_LOGI(tag, "  %s: font=%p get_glyph_dsc=%p get_glyph_bitmap=%p line_height=%d",
                name, f,
                f ? (void*)f->get_glyph_dsc    : nullptr,
                f ? (void*)f->get_glyph_bitmap : nullptr,
                f ? f->line_height : -1);
    };
    dump_font("emoji_label_",  emoji_label_);
    dump_font("chat_top",      chat_message_label_in_top_);
    dump_font("battery",       battery_label_);
    dump_font("network",       network_label_);
    dump_font("status",        status_label_);
    dump_font("notification",  notification_label_);
}
