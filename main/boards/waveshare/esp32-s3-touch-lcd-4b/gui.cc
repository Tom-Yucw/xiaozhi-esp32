#include <material_symbols.h>
#include <noto_emoji.h>
#include <set>

#include "board.h"              // Board::GetInstance()
#include "cJSON.h"
#include "config.h"
#include "display/lcd_display.h"
#include "gui.h"
#include "lvgl_theme.h"
#include "network_interface.h"  // NetworkInterface::CreateHttp()
#include "wifi_manager.h"

static const char* TAG = "CustomDisplay";

// 灯的名称配置 {"马桶", "浴室", "洗漱", "浴缸", "灯带"};
const static char* light_room_zhuwei[] = {"洗漱", "马桶", "浴缸", "淋浴", "灯带"};
const static char* light_room_shufang[] = {"右柜", "左柜", "茶柜", "窗帘", "主灯", "吊灯"};

LV_IMG_DECLARE(light_on_image);
LV_IMG_DECLARE(light_off_image);
LV_FONT_DECLARE(light_names_font);

CustomDisplay::CustomDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
                             int width, int height, int offset_x, int offset_y,
                             bool mirror_x, bool mirror_y, bool swap_xy)
    : RgbLcdDisplay(panel_io, panel, width, height, offset_x, offset_y, mirror_x, mirror_y, swap_xy) {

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

static void time_update_cb(lv_timer_t* timer) {
    // 1. 从定时器中取出之前传入的标签对象
    lv_obj_t* time_label = (lv_obj_t*)lv_timer_get_user_data(timer);
    if (time_label == NULL) return;

    // 2. 获取当前系统时间
    time_t now = time(NULL);
    struct tm* tm_now = localtime(&now);

    // 3. 保持你原有的时间有效性判断，只在年份有效时更新
    if (tm_now->tm_year >= 2025 - 1900) {
        char time_str[16];
        strftime(time_str, sizeof(time_str), "%H:%M:%S", tm_now);
        lv_label_set_text(time_label, time_str);
    }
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


void CustomDisplay::BottomEventCB(lv_event_t* e) {
    // user_data 现在传递的是 CustomDisplay*（即 this）
    auto* self = static_cast<CustomDisplay*>(lv_event_get_user_data(e));
    if (self == nullptr) return;

    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t* ta = static_cast<lv_obj_t*>(lv_event_get_target(e));
    auto id = static_cast<BottomId>(reinterpret_cast<uintptr_t>(lv_obj_get_user_data(ta))); // 对象 user_data

    lv_obj_t* label = lv_obj_get_child(ta, 0);
    const char* text = lv_label_get_text(label);
    ESP_LOGI(TAG, "Btn %s[id=%d] is clicked", text, static_cast<int>(id));
 
    switch (id) {
        case kBottomRoom:
            self->OnChangeRoom();
            break;
        case kBottomConn:
            self->OnConnectPress();
            break;
        case kBottomScan:
            self->StartWifiScan();
            break;
        case kBottomPort:
            self->OnSavePress();
            break;
    }
}

void CustomDisplay::InputEventCB(lv_event_t* e) {
    // user_data 现在传递的是 CustomDisplay*（即 this）
    auto* self = static_cast<CustomDisplay*>(lv_event_get_user_data(e));
    if (self == nullptr) return;

    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t* ta = static_cast<lv_obj_t*>(lv_event_get_target(e));
    lv_obj_t* kb = self->key_board_;   // 直接通过成员变量取键盘

    if (code == LV_EVENT_FOCUSED) {
        lv_keyboard_set_textarea(kb, ta);
        lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);
        self->reset_height_for_titleview(ta, false);
    } else if (code == LV_EVENT_DEFOCUSED) {
        lv_keyboard_set_textarea(kb, NULL);
        lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
        self->reset_height_for_titleview(ta);
    } else if (code == LV_EVENT_READY) {
        // 这里可以根据 id 判断是哪个 input 输入，分别处理保存逻辑
        auto id = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(ta));
        const char* text = lv_textarea_get_text(ta);
        switch (id) {
            case kInputPwd:
                self->wifi_password_ = text ? text : "";
                break;
            case kInputIp:
                self->server_ip_ = text ? text : "";
                break;
            case kInputPort:
                self->server_port_ = text ? text : "";
                break;
        }
        lv_keyboard_set_textarea(kb, NULL);
        lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_state(ta, LV_STATE_FOCUSED);
        self->reset_height_for_titleview(ta);
    } else if (code == LV_EVENT_CANCEL) {
        lv_keyboard_set_textarea(kb, NULL);
        lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_state(ta, LV_STATE_FOCUSED);
        self->reset_height_for_titleview(ta);
    }
}

void CustomDisplay::ComboboxEventCB(lv_event_t* e) {
    // user_data 现在传递的是 CustomDisplay*（即 this）
    auto* self = static_cast<CustomDisplay*>(lv_event_get_user_data(e));
    if (self == nullptr) return;

    lv_obj_t* dropdown = static_cast<lv_obj_t*>(lv_event_get_target(e));
    auto id = static_cast<ComboxId>(reinterpret_cast<uintptr_t>(lv_obj_get_user_data(dropdown))); // 对象 user_data

    lv_obj_t* list = lv_dropdown_get_list(dropdown);
    if (list == nullptr) return;

    lv_obj_set_style_bg_color(list, lv_color_hex(0x1b263b), 0);
    lv_obj_set_style_border_color(list, lv_color_hex(0x3d565c), 0);
    lv_obj_set_style_text_color(list, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(list, &light_names_font, 0);

    char buf[20];
    lv_dropdown_get_selected_str(dropdown, buf, sizeof(buf)); // 获取选中项的文本

    switch (id)
    {
    case kComboxSSID:
        self->selected_ssid_ = buf;
        break;

    case kComboxRoom:
        self->current_room_ = buf;
        break;
    
    default:
        break;
    }
    ESP_LOGI(TAG, "Selected room %s", buf);
}

void CustomDisplay::LightBtnEventCB(lv_event_t* e) {
    lv_obj_t* ta = static_cast<lv_obj_t*>(lv_event_get_target(e));
    auto ctx = static_cast<LightButtonCtx*>(lv_event_get_user_data(e));
    if (ctx == nullptr || ctx->self == nullptr || ctx->icon == nullptr) return;

    // 切换状态
    bool new_state = !ctx->status;
    ctx->status = new_state;
    ctx->self->SetLight(ctx->index, new_state);

    if (ctx->icon != nullptr && lv_obj_is_valid(ctx->icon)) {
        lv_image_set_src(ctx->icon, new_state ? &light_on_image : &light_off_image);
    }
}



void CustomDisplay::init_top_bar() {
    if (top_bar_ == nullptr) return;

    // ===== top_bar_ 基础：横向 flex，垂直居中 =====
    lv_obj_set_flex_flow(top_bar_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top_bar_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(top_bar_, 4, 0);
    lv_obj_set_style_pad_column(top_bar_, 6, 0);
    lv_obj_set_style_radius(top_bar_, 0, 0);
    lv_obj_set_style_clip_corner(top_bar_, false, 0);
    lv_obj_set_style_bg_opa(top_bar_, LV_OPA_COVER, 0);
    lv_obj_set_height(top_bar_, 50);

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
    lv_obj_set_style_clip_corner(mid_container, true, 0);
    lv_obj_set_flex_flow(mid_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(mid_container, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    if (status_label_ != nullptr) {
        lv_obj_set_parent(status_label_, mid_container);
        lv_obj_set_style_bg_opa(status_label_, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(status_label_, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(status_label_, 0, LV_PART_MAIN);
        lv_label_set_text(status_label_, "");
        lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_size(status_label_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        // lv_obj_move_foreground(status_label_);
    }

    chat_message_label_in_top_ = lv_label_create(mid_container);
    lv_label_set_long_mode(chat_message_label_in_top_, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_width(chat_message_label_in_top_, LV_PCT(100));
    lv_obj_set_style_text_align(chat_message_label_in_top_, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(chat_message_label_in_top_, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(chat_message_label_in_top_, lv_color_white(), 0);
    lv_label_set_text(chat_message_label_in_top_, "");
    lv_obj_add_flag(chat_message_label_in_top_, LV_OBJ_FLAG_HIDDEN);

    // ========== 右侧：时间 + 电池 + WiFi ==========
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

    lv_obj_t* time_label = lv_label_create(right_status_container);
    lv_obj_set_style_text_font(time_label, &light_names_font, 0);
    lv_obj_set_style_text_color(time_label, lv_color_white(), 0);
    time_t now = time(NULL);
    struct tm* tm_now = localtime(&now);
    if (tm_now->tm_year >= 2025 - 1900) {
        char time_str[16];
        strftime(time_str, sizeof(time_str), "%H:%M", tm_now);
        lv_label_set_text(time_label, time_str);
    }
    lv_timer_create(time_update_cb, 1000, time_label);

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
    // 让 top_bar 的尺寸先算出来，init_tab_view() 改成基于 top_bar_ 定位并算高度
    lv_obj_update_layout(container_);

    // TileView
    tileview_ = lv_tileview_create(container_);
    lv_obj_set_style_bg_opa(tileview_, LV_OPA_TRANSP, 0);   // 透明，让 container 背景透出
    lv_obj_set_style_border_width(tileview_, 0, 0);
    lv_obj_set_style_pad_all(tileview_, 0, 0);
    lv_obj_set_scroll_dir(tileview_, LV_DIR_HOR); // 设置滚动方向仅为水平

    // ★ 关键：贴在 top_bar 下方，高度 = 容器高 - top_bar 高
    lv_coord_t top_h = (top_bar_ != nullptr) ? lv_obj_get_height(top_bar_) : 0;
    lv_obj_align_to(tileview_, top_bar_, LV_ALIGN_OUT_BOTTOM_MID, 0, 0);
    lv_obj_set_width(tileview_, lv_pct(100));
    lv_obj_set_height(tileview_, lv_obj_get_height(container_) - top_h);


    // ========== 第一页：灯控制（5 个按钮）==========
    lv_obj_t* tile1 = lv_tileview_add_tile(tileview_, 0, 0, LV_DIR_RIGHT);
    lv_obj_set_style_border_width(tile1, 0, 0);
    lv_obj_set_style_bg_opa(tile1, LV_OPA_TRANSP, 0);
    lv_obj_set_scroll_dir(tile1, LV_DIR_HOR); // 设置滚动方向仅为水平
    InitLightControls(tile1);


    // ========== 第二页：设置（WiFi + Server）==========
    lv_obj_t* tile2 = lv_tileview_add_tile(tileview_, 1, 0, LV_DIR_LEFT);
    lv_obj_set_style_border_width(tile2, 0, 0);
    lv_obj_set_style_bg_opa(tile2, LV_OPA_TRANSP, 0);
    lv_obj_set_scroll_dir(tile2, LV_DIR_HOR); // 设置滚动方向仅为水平
    InitSettingControls(tile2);
}


lv_obj_t* CustomDisplay::make_a_light_btn(LightButtonCtx& lbc) {
    lv_obj_t* btn = lv_button_create(light_page_);
    lv_obj_set_height(btn, lbc.height); // 给固定高度即可(大于图标高度108)
    lv_obj_set_width(btn, lbc.width);
    
    // 按钮内部 Flex 布局：左图标，右文字
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    
    // 给按钮内部一点内边距
    lv_obj_set_style_pad_all(btn, 10, 0); 

    // 默认状态：背景透明，去掉边框和阴影
    auto sel = (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_DEFAULT;
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, sel);
    lv_obj_set_style_border_width(btn, 2, sel);
    lv_obj_set_style_shadow_width(btn, 2, sel);
    lv_obj_set_style_border_color(btn, lv_color_hex(0x3f3f4a), LV_PART_MAIN);
    lv_obj_set_style_radius(btn, 10, sel); // 保持圆角

    // 选中（灯亮）状态：保持背景色
    sel = (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_CHECKED;
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, sel);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x7f7f7a), sel);

    // 按下反馈（可选）：按住时颜色更深一点
    sel = (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_PRESSED;
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, sel);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x5f5f5a), sel);

    // 让按钮支持 CHECKED 状态
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CHECKABLE);
    if (lbc.status) { lv_obj_add_state(btn, LV_STATE_CHECKED); }

    // 图片在左
    lbc.icon = lv_image_create(btn);
    // 根据状态判断初始加载哪张图, 注：你的图片尺寸是 48x77，这里不需要强行修改大小，维持原样即可。
    lv_image_set_src(lbc.icon, lbc.status ? &light_on_image : &light_off_image);

    // 文字在右
    lv_obj_t* name_label = lv_label_create(btn);
    lv_label_set_text(name_label, lbc.name.c_str());
    lv_obj_set_style_text_font(name_label, &light_names_font, 0);
    lv_obj_set_style_text_color(name_label, lv_color_white(), 0);

    // 给文字和图标之间留一点间距：最后一排空隙更大一些
    lv_obj_set_style_pad_left(name_label, lbc.inter, 0); 

    // 事件回调
    lv_obj_add_event_cb(btn, LightBtnEventCB, LV_EVENT_CLICKED, &lbc);

    return btn;
}

void CustomDisplay::init_room_zhuwei_lights() {
    lv_obj_clean(light_page_);
    auto& arr = light_ctx_["zhuwei"];   // std::map 节点地址稳定
    for (int i = 0; i < 5; i++) {
        auto& ctx = arr[i];
        ctx.index = i;
        ctx.inter = (i == 4) ? 80 : 20;
        ctx.self = this;
        ctx.status = false;
        ctx.height = 120;
        ctx.width = (i == 4) ? DISPLAY_WIDTH - 40 : LV_PCT(46);  // 根据索引设置宽度：前4个占位一半，第5个占满整行
        ctx.name = light_room_zhuwei[i];
        make_a_light_btn(ctx);
    }
}

void CustomDisplay::init_room_shufang_lights() {
    lv_obj_clean(light_page_);
    auto& arr = light_ctx_["shufang"];   // std::map 节点地址稳定
    for (int i = 0; i < 6; i++) {
        auto& ctx = arr[i];
        ctx.index = i;
        ctx.inter = 20;
        ctx.self = this;
        ctx.status = false;
        ctx.height = 120;
        ctx.width = LV_PCT(46);
        ctx.name = light_room_shufang[i];
        make_a_light_btn(ctx);
    }
}

void CustomDisplay::InitLightControls(lv_obj_t* tile) {
    light_page_ = lv_obj_create(tile);
    lv_obj_set_size(light_page_, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(light_page_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(light_page_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_color(light_page_, lv_color_hex(0x1a1a2e), 0);
    lv_obj_set_style_bg_opa(light_page_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(light_page_, 0, 0);
    lv_obj_set_scroll_dir(light_page_, LV_DIR_HOR); // 设置滚动方向仅为水平

    // 1. 页面整体 Flex 布局：横向排列，允许换行
    lv_obj_set_flex_flow(light_page_, LV_FLEX_FLOW_ROW_WRAP);
    // 水平方向两端/均匀对齐，垂直方向靠上对齐，交叉轴居中
    lv_obj_set_flex_align(light_page_, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    
    // 页面内边距和行间距
    lv_obj_set_style_pad_left(light_page_, 10, 0); 
    lv_obj_set_style_pad_right(light_page_, 10, 0); 
    lv_obj_set_style_pad_top(light_page_, 20, 0); // 单独把顶部 padding 调大
    lv_obj_set_style_pad_row(light_page_, 16, 0); // 行间距
    
    lv_obj_set_style_bg_color(light_page_, lv_color_hex(0x1a1a2e), 0);
    lv_obj_set_style_bg_opa(light_page_, LV_OPA_COVER, 0);

    if(current_room_ == "主卫") { init_room_zhuwei_lights(); }
    else if(current_room_ == "书房") { init_room_shufang_lights(); }
}

void CustomDisplay::OnLightToggle(int index) {
    if (index < 0 || index >= maxLightCount) return;

    // map btn index to light index
    // if(current_room_ == "主卧") { index += 12; }  // 主卧一一对应
    SetLight(index, true);
}

void CustomDisplay::SetLight(int index, bool on) {
    if (index < 0 || index >= maxLightCount) return;

    // 组装 URL
    std::string ip = server_ip_.empty() ? "192.168.3.5" : server_ip_;
    std::string port = server_port_.empty() ? "3000" : server_port_;
    std::string url = "http://" + ip + ":" + port + "/api/light/control";

    // 字符串拼 JSON（避免 cJSON 依赖）
    // {"room":"主卧","light":{"index":1},"action":"toggle"}
    auto room = current_room_;
    if (room == "主卫") { room = "主卧"; }

    std::string body = "{";
    body += "\"room\":\"";
    body += current_room_;
    body += "\",\"light\":{";
    body += "\"index\":" + std::to_string(index + 1);
    body += "},\"action\":\"toggle\"}";
    ESP_LOGI(TAG, "POST %s body=%s", url.c_str(), body.c_str());

    auto* ctx = new LightHttpCtx{url, body};

    xTaskCreate([](void* arg) {
        auto* ctx = static_cast<LightHttpCtx*>(arg);

        auto* network = Board::GetInstance().GetNetwork();
        if (network == nullptr) {
            ESP_LOGE(TAG, "GetNetwork() is null");
            delete ctx;
            vTaskDelete(nullptr);
            return;
        }

        auto http = network->CreateHttp(0);
        if (http == nullptr) {
            ESP_LOGE(TAG, "CreateHttp() failed");
            delete ctx;
            vTaskDelete(nullptr);
            return;
        }

        http->SetTimeout(3000);
        http->SetHeader("Content-Type", "application/json");
        http->SetContent(std::move(ctx->body));
        auto open_res = http->Open("POST", ctx->url);
        if (!open_res) {
            ESP_LOGE(TAG, "Open failed");
            http->Close();
            delete ctx;
            vTaskDelete(nullptr);
            return;
        }

        auto status_res = http->GetStatusCode();
        if (status_res) {
            ESP_LOGI(TAG, "Light control POST -> %d", *status_res);
            std::string body_res = http->ReadAll();
            if (!body_res.empty()) {
                ESP_LOGI(TAG, "resp: %s", body_res.c_str());
            }
        } else {
            ESP_LOGE(TAG, "Light control POST failed");
        }

        http->Close();
        delete ctx;
        vTaskDelete(nullptr);
    }, "light_http", 6144, ctx, 5, nullptr);

    // 更新 UI 用的内部状态
    ESP_LOGI(TAG, "Light %d set to %s", index + 1, on ? "ON" : "OFF");
}


lv_obj_t* CustomDisplay::make_btn(lv_obj_t* parent, const char* name, BottomId id) {
    lv_obj_t* btn = lv_obj_create(parent);
    lv_obj_set_size(btn, lv_pct(23), 40);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(btn, 5, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);

    // ---------- 默认状态 ----------
    auto sel_def = (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_DEFAULT;
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x6f6b6b), sel_def);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, sel_def);

    // ---------- 按下状态：变暗 + 微缩 + 阴影下沉 ----------
    auto sel_press = (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_PRESSED;
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x3f3b3b), sel_press);
    lv_obj_set_style_transform_width(btn,  -4, sel_press); // 左右各缩 2px
    lv_obj_set_style_transform_height(btn, -4, sel_press); // 上下各缩 2px
    lv_obj_set_style_shadow_width(btn, 6, sel_press);
    lv_obj_set_style_shadow_opa(btn, LV_OPA_30, sel_press);
    lv_obj_set_style_shadow_color(btn, lv_color_hex(0x000000), sel_press);

    // ---------- 过渡动画（让状态切换不是瞬间跳变） ----------
    static const lv_style_prop_t trans_props[] = {
        LV_STYLE_BG_COLOR,
        LV_STYLE_TRANSFORM_WIDTH,
        LV_STYLE_TRANSFORM_HEIGHT,
        LV_STYLE_SHADOW_WIDTH,
        LV_STYLE_SHADOW_OPA,
        LV_STYLE_PROP_INV
    };
    static lv_style_transition_dsc_t trans;
    static bool trans_inited = false;
    if (!trans_inited) {
        lv_style_transition_dsc_init(&trans, trans_props, lv_anim_path_ease_out, 120, 0, nullptr);
        trans_inited = true;
    }
    lv_obj_set_style_transition(btn, &trans, sel_def);
    lv_obj_set_style_transition(btn, &trans, sel_press);

    lv_obj_set_user_data(btn, reinterpret_cast<void*>(static_cast<uintptr_t>(id)));
    lv_obj_add_event_cb(btn, BottomEventCB, LV_EVENT_CLICKED, this);

    lv_obj_t* label = lv_label_create(btn);
    lv_label_set_text(label, name);
    lv_obj_set_size(label, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_text_color(label, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(label, &light_names_font, 0);
    lv_obj_center(label);

    return btn;
}

lv_obj_t* CustomDisplay::make_combbox(lv_obj_t* parent, const char* items, ComboxId id) {
    auto list_container_ = lv_dropdown_create(parent);   // 行里创建下拉框
    lv_obj_set_style_text_font(list_container_, &light_names_font, 0);
    lv_dropdown_set_options(list_container_, items);      // \n 分隔的选项列表
    lv_dropdown_set_dir(list_container_, LV_DIR_BOTTOM);  // 列表向下弹出（默认）[reference:4]
    lv_obj_set_width(list_container_, lv_pct(45));        // 宽度占 60%，和之前布局一致
    // 按钮部分：背景、边框、文字颜色
    lv_obj_set_style_bg_color(list_container_, lv_color_hex(0x1b263b), 0);
    lv_obj_set_style_border_color(list_container_, lv_color_hex(0x3d565c), 0);
    lv_obj_set_style_text_color(list_container_, lv_color_hex(0xffffff), 0);

    // ★ 创建后立刻设置列表样式，不要等到事件回调里
    lv_obj_t* list = lv_dropdown_get_list(list_container_);
    if (list != nullptr) {
        auto sel =  (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_DEFAULT;
        lv_obj_set_style_text_font(list, &light_names_font, sel);
        lv_obj_set_style_bg_color(list, lv_color_hex(0x1b263b), sel);
        lv_obj_set_style_border_color(list, lv_color_hex(0x3d565c), sel);
        lv_obj_set_style_text_color(list, lv_color_hex(0xffffff), sel);
    }

    lv_obj_set_user_data(list_container_, reinterpret_cast<void*>(static_cast<uintptr_t>(id)));
    lv_obj_add_event_cb(list_container_, ComboboxEventCB, LV_EVENT_VALUE_CHANGED, this);

    return list_container_;
}

lv_obj_t* CustomDisplay::make_groupbox(lv_obj_t* parent, const char* name) {
    lv_obj_t* groupbox = lv_obj_create(parent);
    lv_obj_set_size(groupbox, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(groupbox, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(groupbox, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(groupbox, 0, 0);
    lv_obj_set_style_pad_row(groupbox, 10, 0);
    lv_obj_set_style_bg_opa(groupbox, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(groupbox, 2, 0);
    lv_obj_set_style_border_color(groupbox, lv_color_hex(0x4db6ac), 0);
    // ★ groupbox 只画下/左/右，顶部交给标题
    lv_obj_set_style_border_side(groupbox,
        static_cast<lv_border_side_t>(LV_BORDER_SIDE_BOTTOM | LV_BORDER_SIDE_LEFT | LV_BORDER_SIDE_RIGHT),
        0);
    lv_obj_set_style_radius(groupbox, 10, 0);   // 底部圆角
    lv_obj_clear_flag(groupbox, LV_OBJ_FLAG_SCROLLABLE);

    // ==================== 标题容器 ====================
    // 作为 flex 第一行，内部包含 group_title + bottom_line，一起平移
    lv_obj_t* title_container = lv_obj_create(groupbox);
    lv_obj_set_size(title_container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(title_container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(title_container, 0, 0);
    lv_obj_set_style_pad_all(title_container, 0, 0);
    lv_obj_set_style_radius(title_container, 0, 0);
    lv_obj_set_flex_flow(title_container, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(title_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_translate_y(title_container, 0, 0);   // 压在 groupbox 外框顶边

    // ---- group_title：顶部圆角 + 左右边框 ----
    lv_obj_t* group_title = lv_label_create(title_container);
    lv_label_set_text(group_title, name);
    lv_obj_set_size(group_title, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(group_title, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(group_title, 0, 0);
    lv_obj_set_style_pad_top(group_title, 5, 0);
    lv_obj_set_style_pad_left(group_title, 5, 0);
    lv_obj_set_style_text_color(group_title, lv_color_hex(0xffff00), 0);
    lv_obj_set_style_text_font(group_title, &light_names_font, 0);
    lv_obj_set_style_border_width(group_title, 2, 0);
    lv_obj_set_style_border_color(group_title, lv_color_hex(0x4db6ac), 0);
    lv_obj_set_style_border_side(group_title,
        static_cast<lv_border_side_t>(LV_BORDER_SIDE_TOP | LV_BORDER_SIDE_LEFT | LV_BORDER_SIDE_RIGHT),
        0);
    lv_obj_set_style_radius(group_title, 15, 0);   // 仅顶部圆弧
    lv_obj_set_style_transform_width(group_title, 4, 0);   // 左右各扩 2px 与 groupbox 对齐

    // ---- bottom_line：底部直角 border，无圆角 ----
    lv_obj_t* bottom_line = lv_obj_create(title_container);
    lv_obj_set_size(bottom_line, lv_pct(100), 2);
    lv_obj_set_style_bg_color(bottom_line, lv_color_hex(0x4db6ac), 0);
    lv_obj_set_style_bg_opa(bottom_line, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bottom_line, 0, 0);
    lv_obj_set_style_radius(bottom_line, 0, 0);   // ★ 直角，无 radius
    lv_obj_set_style_pad_all(bottom_line, 0, 0);
    lv_obj_clear_flag(bottom_line, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_transform_width(bottom_line, 4, 0);   // 同上，与 groupbox 对齐

    lv_obj_t* context = lv_obj_create(groupbox);
    lv_obj_set_size(context, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(context, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(context, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_top(context, 0 ,0);
    lv_obj_set_style_pad_row(context, 10, 0);
    lv_obj_set_style_border_width(context, 0, 0);
    lv_obj_set_style_bg_opa(context, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(context, LV_OBJ_FLAG_SCROLLABLE);  // 交给外层滚动

    return context;
}



void CustomDisplay::reset_height_for_titleview(lv_obj_t* target, bool expand)
{
    if(expand) {
        if(!tileview_ || !container_) { return; }

        // 恢复 tileview_ 原始高度
        lv_coord_t top_h = (top_bar_ != nullptr) ? lv_obj_get_height(top_bar_) : 0;
        lv_obj_set_height(tileview_, lv_obj_get_height(container_) - top_h);
        lv_obj_update_layout(tileview_);
    } else {
        if(!key_board_ || !tileview_ || !container_) { return; }

        // 1. 计算新高度：容器总高 - top_bar 高 - 键盘高
        lv_coord_t kb_h = lv_obj_get_height(key_board_);
        lv_coord_t top_h = (top_bar_ != nullptr) ? lv_obj_get_height(top_bar_) : 0;
        lv_coord_t new_tv_h = lv_obj_get_height(container_) - top_h - kb_h;

        // 2. 缩小 tileview_（setting_page_ 的高度是 lv_pct(100)，会自动跟随缩小）
        lv_obj_set_height(tileview_, new_tv_h);

        // 3. 刷新布局，让 setting_page_ 的滚动区域立即更新
        lv_obj_update_layout(tileview_);

        // 4. 现在再把输入框滚动到可见区域内
        lv_obj_scroll_to_view_recursive(target, LV_ANIM_ON);
    }
}


void CustomDisplay::ShowScanningNotification() {
    if (notification_label_ == nullptr) return;
    lv_label_set_text(notification_label_, "扫描中...");
    lv_obj_remove_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(notification_label_);
}

void CustomDisplay::HideScanningNotification() {
    if (notification_label_ == nullptr) return;
    lv_obj_add_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
}

void CustomDisplay::StartWifiScan() {
    if (wifi_scan_running_.load()) return;
    wifi_scan_running_.store(true);
    ShowScanningNotification();

    auto& wifi = WifiManager::GetInstance();
    wifi.RequestExternalScan();

    xTaskCreate([](void* arg) {
        auto* self = static_cast<CustomDisplay*>(arg);
        auto& wifi = WifiManager::GetInstance();

        std::vector<std::string> ssids;
        for (int i = 0; i < 50; i++) {          // 最多等待 5 秒
            vTaskDelay(pdMS_TO_TICKS(100));
            ssids = wifi.GetScannedSsids();
            if (!ssids.empty()) break;
        }

        std::string list;
        std::set<std::string> seen;
        for (auto& s : ssids) {
            if (!seen.insert(s).second) continue;
            if (!list.empty()) list += "\n";
            list += s;
        }

        // 通过 WifiManager 获取当前已连接的 SSID
        self->selected_ssid_ = wifi.GetSsid();

        struct Payload {
            CustomDisplay* self;
            std::string list;
            std::string connected_ssid;
        };
        auto* p = new Payload{self, list, self->selected_ssid_};

        // 回 UI 线程
        {
            DisplayLockGuard lock(self);
            lv_async_call([](void* ud) {
                auto* pld = static_cast<Payload*>(ud);
                {
                    DisplayLockGuard lock(pld->self);
 
                    if (!pld->list.empty() && pld->self->wifi_ssid_dropdown_ != nullptr && lv_obj_is_valid(pld->self->wifi_ssid_dropdown_)) {
                        lv_dropdown_set_options(pld->self->wifi_ssid_dropdown_, pld->list.c_str());
                        int sel = -1;
                        if (!pld->connected_ssid.empty()) {
                            sel = lv_dropdown_get_option_index(pld->self->wifi_ssid_dropdown_, pld->connected_ssid.c_str());
                        }
                        lv_dropdown_set_selected(pld->self->wifi_ssid_dropdown_, (sel >= 0) ? sel : 0);
                        ESP_LOGI(TAG, "WiFi list updated, connected='%s', sel=%d", pld->connected_ssid.c_str(), sel);
                    } else {
                        ESP_LOGW(TAG, "WiFi scan finished but list empty");
                    }
                }

                pld->self->HideScanningNotification(); 
                pld->self->wifi_scan_running_.store(false);
                delete pld;
            }, p);
        }

        self->wifi_scan_running_.store(false);
        vTaskDelete(nullptr);
    }, "wifi_scan_wait", 4096, this, 5, nullptr);
}

void CustomDisplay::init_wifi_settings(lv_obj_t* parent) {
    auto wifi_group_ = make_groupbox(parent, "WiFi设置");

    // WiFi 标题行（标题 + SSID 名称）
    auto wifi_section_ = lv_obj_create(wifi_group_);
    lv_obj_set_size(wifi_section_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(wifi_section_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(wifi_section_, 0, 0);
    lv_obj_set_style_pad_all(wifi_section_, 0, 0);
    lv_obj_set_flex_flow(wifi_section_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wifi_section_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    auto ssid_label_ = lv_label_create(wifi_section_);
    lv_label_set_text(ssid_label_, "Name:");
    lv_obj_set_size(ssid_label_, lv_pct(20), LV_SIZE_CONTENT);
    lv_obj_set_style_text_align(ssid_label_, LV_TEXT_ALIGN_RIGHT, 0);  // 文字右对齐
    lv_obj_set_style_text_color(ssid_label_, lv_color_hex(0xffffff), 0);

    // SSID 列表容器（下拉框）, 扫描按钮
    wifi_ssid_dropdown_ = make_combbox(wifi_section_, selected_ssid_.c_str(), kComboxSSID);
    make_btn(wifi_section_, LV_SYMBOL_REFRESH" Scan", kBottomScan);

    // 密码输入区域（初始隐藏）
    auto pwd_section_ = lv_obj_create(wifi_group_);
    lv_obj_set_size(pwd_section_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(pwd_section_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pwd_section_, 0, 0);
    lv_obj_set_style_pad_all(pwd_section_, 0, 0);
    lv_obj_set_flex_flow(pwd_section_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pwd_section_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* pwd_label = lv_label_create(pwd_section_);
    lv_label_set_text(pwd_label, "Password:");
    lv_obj_set_size(pwd_label, lv_pct(20), LV_SIZE_CONTENT);
    lv_obj_set_style_text_align(pwd_label, LV_TEXT_ALIGN_RIGHT, 0);  // 文字右对齐
    lv_obj_set_style_text_color(pwd_label, lv_color_hex(0xffffff), 0);

    auto password_input_ = lv_textarea_create(pwd_section_);
    lv_textarea_set_one_line(password_input_, true);      // 单行模式，高度紧凑
    lv_textarea_set_password_mode(password_input_, true); // 密码模式：输入显示为圆点
    lv_textarea_set_placeholder_text(password_input_, "******");
    lv_obj_set_width(password_input_, lv_pct(45));        // 和 label 时占的宽度一致
    lv_obj_set_style_bg_opa(password_input_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_text_color(password_input_, lv_color_hex(0xffff00), LV_PART_MAIN);
    lv_obj_set_style_border_color(password_input_, lv_color_hex(0x3d565c), 0);
    lv_obj_set_user_data(password_input_, reinterpret_cast<void*>(kInputPwd));
    lv_obj_add_event_cb(password_input_, InputEventCB, LV_EVENT_ALL, this);

    // 连接按钮
    make_btn(pwd_section_, "Connect", kBottomConn);
}

void CustomDisplay::init_server_settings(lv_obj_t* parent) {
    // ==================== Server 分组 ====================
    auto server_group_ = make_groupbox(parent, "Server 设置");

    // Server 标题行（标题 + IP + 端口）
    auto server_section_ = lv_obj_create(server_group_);
    lv_obj_set_size(server_section_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(server_section_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(server_section_, 0, 0);
    lv_obj_set_style_pad_all(server_section_, 0, 0);
    lv_obj_set_flex_flow(server_section_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(server_section_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* server_title = lv_label_create(server_section_);
    lv_label_set_text(server_title, "Server IP:");
    lv_obj_set_size(server_title, lv_pct(20), LV_SIZE_CONTENT);
    lv_obj_set_style_text_align(server_title, LV_TEXT_ALIGN_RIGHT, 0);  // 文字右对齐
    lv_obj_set_style_text_color(server_title, lv_color_hex(0xffffff), 0);

    // IP
    auto ip_input_ = lv_textarea_create(server_section_);
    lv_textarea_set_one_line(ip_input_, true);      // 单行模式，高度紧凑
    lv_textarea_set_placeholder_text(ip_input_, "192.168.3.5");
    lv_obj_set_width(ip_input_, lv_pct(70));        // 和 label 时占的宽度一致
    lv_obj_set_style_bg_opa(ip_input_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_text_color(ip_input_, lv_color_hex(0xffff00), LV_PART_MAIN);
    lv_obj_set_style_border_color(ip_input_, lv_color_hex(0x3d565c), 0);
    lv_obj_set_user_data(ip_input_, reinterpret_cast<void*>(kInputIp));
    lv_obj_add_event_cb(ip_input_, InputEventCB, LV_EVENT_ALL, this);

    // Port
    auto port_section_ = lv_obj_create(server_group_);
    lv_obj_set_size(port_section_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(port_section_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(port_section_, 0, 0);
    lv_obj_set_style_pad_all(port_section_, 0, 0);
    lv_obj_set_flex_flow(port_section_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(port_section_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* port_label = lv_label_create(port_section_);
    lv_label_set_text(port_label, "Port:");
    lv_obj_set_size(port_label, lv_pct(20), LV_SIZE_CONTENT);
    lv_obj_set_style_text_align(port_label, LV_TEXT_ALIGN_RIGHT, 0);  // 文字右对齐
    lv_obj_set_style_text_color(port_label, lv_color_hex(0xffffff), 0);

    auto port_input_ = lv_textarea_create(port_section_);
    lv_textarea_set_one_line(port_input_, true);      // 单行模式，高度紧凑
    lv_textarea_set_placeholder_text(port_input_, "3000");
    lv_obj_set_width(port_input_, lv_pct(45));        // 和 label 时占的宽度一致
    lv_obj_set_style_bg_opa(port_input_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_text_color(port_input_, lv_color_hex(0xffff00), LV_PART_MAIN);
    lv_obj_set_style_border_color(port_input_, lv_color_hex(0x3d565c), 0);
    lv_obj_set_user_data(port_input_, reinterpret_cast<void*>(kInputPort));
    lv_obj_add_event_cb(port_input_, InputEventCB, LV_EVENT_ALL, this);


    // Server 保存按钮（初始隐藏）
    make_btn(port_section_, "Save", kBottomPort);
}

void CustomDisplay::init_room_settings(lv_obj_t* parent) {
    auto room_group_ = make_groupbox(parent, "房间");

    // WiFi 标题行（标题 + SSID 名称）
    auto room_section_ = lv_obj_create(room_group_);
    lv_obj_set_size(room_section_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(room_section_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(room_section_, 0, 0);
    lv_obj_set_style_pad_all(room_section_, 0, 0);
    lv_obj_set_flex_flow(room_section_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(room_section_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    auto label_ = lv_label_create(room_section_);
    lv_label_set_text(label_, "选择房间:");
    lv_obj_set_size(label_, lv_pct(20), LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(label_, &light_names_font, 0);
    lv_obj_set_style_text_align(label_, LV_TEXT_ALIGN_RIGHT, 0);  // 文字右对齐
    lv_obj_set_style_text_color(label_, lv_color_hex(0xffffff), 0);

    // 面板位置所在的房间
    make_combbox(room_section_, "主卫\n主卧\n次卧\n书房\n餐厅\n客厅\n儿童房", kComboxRoom);

    // 保存按钮
    make_btn(room_section_, "Save", kBottomRoom);
}

void CustomDisplay::InitSettingControls(lv_obj_t* tile) {
    // ================= 主页面：水平排列两个分组 =================
    auto setting_page_ = lv_obj_create(tile);
    lv_obj_set_size(setting_page_, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(setting_page_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(setting_page_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(setting_page_, 20, 0);
    lv_obj_set_style_pad_row(setting_page_, 20, 0);  // 两个分组之间的间距
    lv_obj_set_style_bg_color(setting_page_, lv_color_hex(0x16213e), 0);
    lv_obj_set_style_bg_opa(setting_page_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(setting_page_, 0, 0);
    lv_obj_set_scroll_dir(setting_page_, LV_DIR_ALL);   // 仅水平滚动
    lv_obj_clean(setting_page_);
   
    init_room_settings(setting_page_);

    init_wifi_settings(setting_page_);
    
    init_server_settings(setting_page_);

    // 事件回调注册
    AddWifiSetupCallbacks();
}


void CustomDisplay::OnServerSaveSuccess() {
    ESP_LOGI(TAG, "Server settings saved successfully");
    // TODO: 处理保存成功
}

void CustomDisplay::AddWifiSetupCallbacks() {
    // TODO: 添加键盘/触摸事件处理
    // 这里需要在外部实现具体的交互逻辑
}

void CustomDisplay::OnPasswordSubmit() {
    ESP_LOGI(TAG, "WiFi password submitted: %s", wifi_password_.c_str());
    // TODO: 提交密码并连接
}

void CustomDisplay::OnConnectPress() {
    ESP_LOGI(TAG, "Connect button pressed");
    OnPasswordSubmit();
}

void CustomDisplay::OnSavePress() {
    ESP_LOGI(TAG, "Save button pressed");
    OnServerSaveSuccess();
}

void CustomDisplay::OnChangeRoom() {
    if(current_room_ == "主卫") { init_room_zhuwei_lights(); }
    else if(current_room_ == "书房") { init_room_shufang_lights(); }
}

void CustomDisplay::init_key_board() {
    key_board_ = lv_keyboard_create(lv_scr_act());          // 挂到当前屏幕
    lv_obj_set_size(key_board_, lv_pct(100), lv_pct(45));   // 占下半屏
    lv_obj_align(key_board_, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_flag(key_board_, LV_OBJ_FLAG_HIDDEN);        // 初始隐藏

    // 键盘整体背景
    lv_obj_set_style_bg_color(key_board_, lv_color_hex(0x16213e), LV_PART_MAIN);

    // 普通按键（默认状态）
    lv_obj_set_style_bg_color(key_board_, lv_color_hex(0x0f3460), LV_PART_ITEMS);
    lv_obj_set_style_text_color(key_board_, lv_color_hex(0xffffff), LV_PART_ITEMS);
    lv_obj_set_style_border_color(key_board_, lv_color_hex(0x3d565c), LV_PART_ITEMS);

    // 特殊按键（选中状态）—— 解决 ABC 等按键变白的问题
    auto sel = (lv_style_selector_t)LV_PART_ITEMS | (lv_style_selector_t)LV_STATE_CHECKED;
    lv_obj_set_style_bg_color(key_board_, lv_color_hex(0x0f3460), sel);
    lv_obj_set_style_text_color(key_board_, lv_color_hex(0xffffff), sel);

    // 可选：按下按键时的反馈色
    sel = (lv_style_selector_t)LV_PART_ITEMS | (lv_style_selector_t)LV_STATE_PRESSED;
    lv_obj_set_style_bg_color(key_board_, lv_color_hex(0x3d565c), sel);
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

    // 禁用竖向滚动条
    lv_obj_t* scr = lv_screen_active();
    lv_obj_set_scroll_dir(scr, LV_DIR_HOR); // 设置滚动方向仅为水平
    // lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);  // 彻底移除滚动标志
    // lv_obj_set_style_width(scr, 0, LV_PART_SCROLLBAR);  // 将滚动条的宽度设为 0，或者透明度设为全透明
    // 或者: lv_obj_set_style_bg_opa(scr, LV_OPA_TRANSP, LV_PART_SCROLLBAR);

    init_key_board();
    init_top_bar();
    init_tab_view();
    init_notification_popup();

    StartWifiScan();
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
        // lv_obj_set_size(status_label_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        // lv_obj_set_style_bg_opa(status_label_, LV_OPA_TRANSP, 0);
        // lv_obj_set_style_border_width(status_label_, 0, LV_PART_MAIN);
        // lv_obj_set_style_shadow_width(status_label_, 0, 0);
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

    // 锁外完成 UTF-8 / 字体解析，减少持锁时间
    const char* utf8 = nullptr;
    const lv_font_t* emotion_font = nullptr;
    if (image == nullptr) {
        utf8 = noto_emoji_get_utf8(emotion);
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
    }

    // ==================== 单一锁作用域开始 ====================
    DisplayLockGuard lock(this);

    // 1. 先停止并释放旧的 GIF 控制器，防止旧帧回调与新状态竞争
    if (gif_controller_) {
        gif_controller_->Stop();
        gif_controller_.reset();
    }

    // 2. 字体表情分支
    if (image == nullptr) {
        if (emoji_label_ == nullptr) {
            return false;
        }
        if (emoji_image_ != nullptr) {
            lv_obj_add_flag(emoji_image_, LV_OBJ_FLAG_HIDDEN);
        }
        lv_obj_set_style_text_font(emoji_label_, emotion_font, 0);
        lv_label_set_text(emoji_label_, utf8);
        lv_obj_remove_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);
        return true;
    }

    // 3. GIF 表情分支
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

        LvglGif* self_controller = gif_controller_.get();
        gif_controller_->SetFrameCallback([this, self_controller]() {
            DisplayLockGuard lock(this);
            // 仅当 controller 仍是当前生效的那个时才更新，避免旧回调误操作
            if (emoji_image_ != nullptr && gif_controller_ && gif_controller_.get() == self_controller) {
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
    }

    // 4. 静态图片分支
    if (emoji_image_ == nullptr) {
        ESP_LOGW(TAG, "SetEmotion: emoji_image_ is nullptr, cannot show image");
        return false;
    }
    if (emoji_label_ != nullptr) {
        lv_obj_add_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);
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
    // ==================== 单一锁作用域结束 ====================
}

void CustomDisplay::ClearChatMessages() {
    DisplayLockGuard lock(this);

    if (chat_message_label_in_top_ != nullptr) {
        lv_label_set_text(chat_message_label_in_top_, "");
    }
}
