#include "gui.h"
#include "display/lcd_display.h"
#include "lvgl_theme.h"
#include <material_symbols.h>
#include <noto_emoji.h>

static const char* TAG = "CustomDisplay";

CustomDisplay::CustomDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
                             int width, int height, int offset_x, int offset_y,
                             bool mirror_x, bool mirror_y, bool swap_xy)
    : RgbLcdDisplay(panel_io, panel, width, height, offset_x, offset_y, mirror_x, mirror_y, swap_xy) {}

static const lv_font_t* ResolveFont(LvglTheme* theme) {
    if (theme == nullptr || theme->text_font() == nullptr) {
        return &lv_font_montserrat_16;
    }
    const lv_font_t* f = theme->text_font()->font();
    if (f == nullptr || f->get_glyph_dsc == nullptr || f->get_glyph_bitmap == nullptr || f->line_height <= 0) {
        return &lv_font_montserrat_16;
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

void CustomDisplay::UI_Init() {
    // 背景色已交给主题（Dark 主题自动深色）。
    // 保留空实现以兼容 gui.h 中的声明和既有调用点。
}

void CustomDisplay::init_top_bar() {
    if (top_bar_ == nullptr) return;

    // ===== top_bar_ 基础：横向 flex，垂直居中 =====
    // 背景色由主题提供，不再手动设置黑色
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
        
        // 这里不要再对 emoji_image_ 设置 radius 和 clip_corner 了，没有意义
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
        lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
    }

    chat_message_label_in_top_ = lv_label_create(mid_container);
    lv_label_set_long_mode(chat_message_label_in_top_, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_width(chat_message_label_in_top_, LV_PCT(100));
    lv_obj_set_style_text_align(chat_message_label_in_top_, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(chat_message_label_in_top_, &lv_font_montserrat_16, 0);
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
        lv_obj_set_parent(battery_label_, right_status_container);   // 修复原笔误
        lv_label_set_text(battery_label_, "");
        lv_obj_set_style_text_font(battery_label_, &lv_font_montserrat_16, 0);
    }
    if (network_label_ != nullptr) {
        lv_obj_set_parent(network_label_, right_status_container);
        lv_label_set_text(network_label_, "");
        lv_obj_set_style_text_font(network_label_, &lv_font_montserrat_16, 0);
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

    lv_obj_t* tile1 = lv_tileview_add_tile(tileview_, 0, 0, LV_DIR_RIGHT);
    lv_obj_set_style_bg_opa(tile1, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(tile1, 0, 0);

    lv_obj_t* emoji_placeholder = lv_label_create(tile1);
    lv_label_set_text(emoji_placeholder, LV_SYMBOL_HOME);
    lv_obj_set_style_text_font(emoji_placeholder, &lv_font_montserrat_48, 0);
    lv_obj_center(emoji_placeholder);

    lv_obj_t* tile2 = lv_tileview_add_tile(tileview_, 1, 0, LV_DIR_LEFT);
    lv_obj_set_style_bg_opa(tile2, LV_OPA_TRANSP, 0);
    lv_obj_t* page2_label = lv_label_create(tile2);
    lv_label_set_text(page2_label, "第二页");
    lv_obj_center(page2_label);
}

void CustomDisplay::init_bottom_bar() {
    status_container_ = lv_obj_create(container_);
    lv_obj_set_size(status_container_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(status_container_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(status_container_, 0, 0);
    lv_obj_set_flex_flow(status_container_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status_container_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    if (status_label_ != nullptr) {
        lv_obj_set_parent(status_label_, status_container_);
        lv_obj_set_style_bg_opa(status_label_, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(status_label_, 0, 0);
        lv_obj_set_style_shadow_width(status_label_, 0, 0);
        lv_obj_add_flag(status_label_, LV_OBJ_FLAG_HIDDEN);
    }

    if (notification_label_ != nullptr) {
        lv_obj_set_parent(notification_label_, status_container_);
        lv_obj_set_style_bg_opa(notification_label_, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(notification_label_, 0, 0);
        if (!lv_obj_check_type(notification_label_, &lv_label_class)) {
            lv_obj_set_size(notification_label_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        }
        lv_obj_add_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
    }
}

void CustomDisplay::SetupUI() {
    if (setup_ui_called_) {
        ESP_LOGW(TAG, "SetupUI() called multiple times, skipping duplicate call");
        return;
    }

    RgbLcdDisplay::SetupUI();
    DisplayLockGuard lock(this);

    UI_Init();          // 现在为空实现，保留调用点便于以后扩展
    init_top_bar();
    init_tab_view();
    // init_bottom_bar();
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
