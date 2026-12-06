#include "indicator_host_view.h"

#include <time.h>

struct quota_labels {
    lv_obj_t *amount;
    lv_obj_t *reset;
};

static lv_obj_t *host_status_label;
static lv_obj_t *codex_status_label;
static lv_obj_t *percentages[3];
static lv_obj_t *bars[3];
static struct quota_labels five_hour;
static struct quota_labels weekly;

static lv_obj_t *label_at(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int x, int y)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_pos(label, x, y);
    return label;
}

static const char *codex_label(enum host_codex_state state)
{
    switch (state) {
        case HOST_CODEX_UNKNOWN:     return "No data";
        case HOST_CODEX_IDLE:        return "Idle";
        case HOST_CODEX_RUNNING:     return "Running";
        case HOST_CODEX_APPROVAL:    return "Approval requested";
        case HOST_CODEX_COMPLETED:   return "Turn finished";
        case HOST_CODEX_INTERRUPTED: return "Interrupted";
        case HOST_CODEX_TOOL_ERROR:  return "Tool error";
        case HOST_CODEX_RUNNING_QUIET: return "Running? No recent events";
        default:                     return "--";
    }
}

static struct quota_labels quota_labels_at(lv_obj_t *card, int x)
{
    return (struct quota_labels){
        .amount = label_at(card, &lv_font_montserrat_14, 0xF1F4F7, x, 90),
        .reset = label_at(card, &lv_font_montserrat_12, 0xB3C5D4, x, 109),
    };
}

static void update_quota(const struct quota_labels *labels, const char *name,
                         const struct host_quota_window *window, bool online)
{
    if (!online || !window->available) {
        lv_label_set_text_fmt(labels->amount, "%s  --", name);
        lv_label_set_text(labels->reset, "");
        return;
    }

    lv_label_set_text_fmt(labels->amount, "%s  %u%% left", name, (unsigned)window->remaining);
    time_t reset = (time_t)window->resets_at;
    struct tm local;
    char formatted[16];
    if (reset != 0 && localtime_r(&reset, &local) != NULL &&
        strftime(formatted, sizeof(formatted), "%m/%d %H:%M", &local) != 0) {
        lv_label_set_text_fmt(labels->reset, "Reset %s", formatted);
    } else {
        lv_label_set_text(labels->reset, "Reset --");
    }
}

void indicator_host_view_init(lv_obj_t *card)
{
    lv_obj_t *title = label_at(card, &lv_font_montserrat_16, 0xF1F4F7, 0, 0);
    lv_label_set_text(title, "Mac mini");
    host_status_label = label_at(card, &lv_font_montserrat_14, 0xB3C5D4, 0, 1);
    lv_obj_align(host_status_label, LV_ALIGN_TOP_RIGHT, 0, 1);

    const char *const names[] = {"CPU", "Memory", "Disk"};
    for (int i = 0; i < 3; ++i) {
        int x = i * 140;
        lv_obj_t *name = label_at(card, &lv_font_montserrat_12, 0xB3C5D4, x, 31);
        lv_label_set_text(name, names[i]);
        percentages[i] = label_at(card, &lv_font_montserrat_16, 0xF1F4F7, x + 74, 29);
        lv_obj_set_width(percentages[i], 54);
        lv_obj_set_style_text_align(percentages[i], LV_TEXT_ALIGN_RIGHT, 0);
        bars[i] = lv_bar_create(card);
        lv_obj_set_pos(bars[i], x, 53);
        lv_obj_set_size(bars[i], 128, 5);
        lv_obj_set_style_bg_color(bars[i], lv_color_hex(0x26343F), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bars[i], LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(bars[i], lv_color_hex(0x79C6AA), LV_PART_INDICATOR);
    }

    codex_status_label = label_at(card, &lv_font_montserrat_14, 0xB3C5D4, 0, 69);
    five_hour = quota_labels_at(card, 0);
    weekly = quota_labels_at(card, 210);
    const struct host_status initial = {0};
    indicator_host_view_update(&initial);
}

// 主机可在线而 Codex 没有近期数据。分别显示联动状态、项目状态和额度。
void indicator_host_view_update(const struct host_status *status)
{
    bool online = status->online;
    lv_label_set_text(host_status_label, online ? "Online" :
                      (status->configured ? "Offline" : "Link setup required"));
    lv_obj_set_style_text_color(host_status_label, lv_color_hex(online ? 0x79C6AA : 0xB3C5D4), 0);
    lv_label_set_text_fmt(codex_status_label, "Codex project  %s",
                          online ? codex_label(status->codex) : "--");
    lv_obj_set_style_text_color(codex_status_label,
        lv_color_hex(online && status->codex == HOST_CODEX_APPROVAL ? 0xF2C779 : 0xB3C5D4), 0);

    update_quota(&five_hour, "5h quota", &status->five_hour, online);
    update_quota(&weekly, "Weekly quota", &status->weekly, online);

    const uint8_t values[] = {status->cpu, status->memory, status->disk};
    for (int i = 0; i < 3; ++i) {
        if (online) {
            lv_label_set_text_fmt(percentages[i], "%u%%", (unsigned)values[i]);
        } else {
            lv_label_set_text(percentages[i], "--");
        }
        lv_bar_set_value(bars[i], online ? values[i] : 0, LV_ANIM_OFF);
    }
}
