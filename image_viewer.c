/* 图片查看器：一个独立的 CUI 应用。
 * 打开一张图片后，自动列出它所在文件夹里的全部图片，
 * 左侧列表点击切换，右侧查看器缩放/平移，翻页按钮或 Ctrl+←/→ 切换。 */
#include <cui/cui.h>
#include <cui/cui_app.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#define STRICMP _stricmp
#else
#include <strings.h>
#define STRICMP strcasecmp
#endif

#ifndef MAX_PATH
#define MAX_PATH 260
#endif

#define MAX_IMAGES 512

typedef struct {
    char folder[MAX_PATH];
    char names[MAX_IMAGES][128];
    unsigned long long sizes[MAX_IMAGES];
    int count;
    int sel;
    bool dark;                        /* 明暗主题 */
    cui_texture tex;
    int w, h;
    cui_image_view view;
} state;

static bool is_image_ext(const char *name) {
    const char *ext = strrchr(name, '.');
    if (!ext) return false;
    static const char *exts[] = { ".png", ".jpg", ".jpeg", ".bmp", ".gif", ".tga" };
    for (size_t i = 0; i < sizeof exts / sizeof exts[0]; i++)
        if (STRICMP(ext, exts[i]) == 0) return true;
    return false;
}

static void format_size(unsigned long long n, char *out, size_t cap) {
    if (n >= 1024ull * 1024ull) snprintf(out, cap, "%.1f MB", (double)n / (1024.0 * 1024.0));
    else if (n >= 1024ull) snprintf(out, cap, "%.0f KB", (double)n / 1024.0);
    else snprintf(out, cap, "%llu B", n);
}

/* 从任意一个文件路径取出所在目录，枚举里面的图片 */
static void scan_folder(state *s, const char *path) {
    s->count = 0;
    snprintf(s->folder, sizeof s->folder, "%s", path);
    char *cut = strrchr(s->folder, '\\');
    if (!cut) cut = strrchr(s->folder, '/');
    if (cut) *cut = 0; else snprintf(s->folder, sizeof s->folder, ".");

#ifdef _WIN32
    char pattern[MAX_PATH];
    snprintf(pattern, sizeof pattern, "%s\\*", s->folder);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (!is_image_ext(fd.cFileName)) continue;
        if (s->count >= MAX_IMAGES) break;
        snprintf(s->names[s->count], sizeof s->names[0], "%.127s", fd.cFileName);
        s->sizes[s->count] = ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        s->count++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#endif
}

static int find_index(state *s, const char *name) {
    for (int i = 0; i < s->count; i++)
        if (STRICMP(s->names[i], name) == 0) return i;
    return 0;
}

static void save_last(const state *s);   /* 前置声明：记忆文件写在文件末尾 */

static bool load_image(state *s, cui_ctx *ui, const char *path) {
    char *p = (char *)malloc(MAX_PATH);
    if (!p) return false;
    snprintf(p, MAX_PATH, "%s", path);
    int w = 0, h = 0;
    cui_texture tex = cui_image_load(ui, p, &w, &h);
    free(p);
    if (!tex || !w) {
        if (tex) cui_image_destroy(ui, tex);
        return false;
    }
    if (s->tex) cui_image_destroy(ui, s->tex);
    s->tex = tex;
    s->w = w;
    s->h = h;
    s->view = (cui_image_view){ 0 };   /* 归零 = 适应窗口 */
    return true;
}

static void open_path(state *s, cui_ctx *ui, const char *path) {
    scan_folder(s, path);
    /* 找到被打开的文件在列表中的位置 */
    const char *name = strrchr(path, '\\');
    const char *cut2 = strrchr(path, '/');
    if (cut2 && (!name || cut2 > name)) name = cut2;
    name = name ? name + 1 : path;
    s->sel = find_index(s, name);
    char full[MAX_PATH * 2];
    snprintf(full, sizeof full, "%s\\%s", s->folder, s->names[s->sel]);
    if (load_image(s, ui, full)) save_last(s);
}

static void load_sel(state *s, cui_ctx *ui) {
    if (s->sel < 0 || s->sel >= s->count) return;
    char full[MAX_PATH * 2];
    snprintf(full, sizeof full, "%s\\%s", s->folder, s->names[s->sel]);
    load_image(s, ui, full);
    save_last(s);           /* 每次换图都更新记忆 */
}

static void goto_index(state *s, cui_ctx *ui, int i) {
    if (!s->count) return;
    if (i < 0) i = s->count - 1;
    if (i >= s->count) i = 0;
    s->sel = i;
    load_sel(s, ui);
}

static char g_seed[MAX_PATH];       /* 启动时要打开的图片（第一帧里加载） */
static char g_state_path[MAX_PATH]; /* 记忆文件：exe 旁边的 viewer.state */

static void save_last(const state *s) {
    if (!s->count || s->sel < 0 || s->sel >= s->count) return;
    FILE *f = fopen(g_state_path, "w");
    if (!f) return;
    fprintf(f, "%s\\%s\n", s->folder, s->names[s->sel]);
    fprintf(f, "theme %d\n", s->dark ? 1 : 0);
    fclose(f);
}

static void frame(cui_ctx *ui, void *user) {
    state *s = user;
    if (g_seed[0]) {                /* 第一帧：打开启动图并扫描它的文件夹 */
        open_path(s, ui, g_seed);
        g_seed[0] = 0;
    }

    /* 快捷键：Ctrl+←/→ 或 PgUp/PgDn 切换，Home/End 首尾。
     * 方向键不加修饰键时不占用——那是查看器的平移键。 */
    if (s->count) {
        if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_LEFT) ||
            cui_key_pressed(ui, CUI_KEY_PAGE_UP))
            goto_index(s, ui, s->sel - 1);
        if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_RIGHT) ||
            cui_key_pressed(ui, CUI_KEY_PAGE_DOWN))
            goto_index(s, ui, s->sel + 1);
        if (cui_key_pressed(ui, CUI_KEY_HOME)) goto_index(s, ui, 0);
        if (cui_key_pressed(ui, CUI_KEY_END)) goto_index(s, ui, s->count - 1);
    }

    cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .bg = CUI_COLOR_BACKGROUND) {
        cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .pad = 16, .gap = 12) {
            /* 顶栏：标题 + 主题切换 + 翻页 + 打开 */
            cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .width = CUI_FILL) {
                cui_heading(ui, "图片查看器", 3);
                cui_spacer(ui);
                cui_textf(ui, "%d / %d", s->count ? s->sel + 1 : 0, s->count);
                if (cui_icon_button(ui, CUI_ICON_CHEVRON_LEFT, .tooltip = "上一张", .size = CUI_SIZE_SM))
                    goto_index(s, ui, s->sel - 1);
                if (cui_icon_button(ui, CUI_ICON_CHEVRON_RIGHT, .tooltip = "下一张", .size = CUI_SIZE_SM))
                    goto_index(s, ui, s->sel + 1);
                if (cui_button(ui, s->dark ? "浅色" : "深色", .icon = s->dark ? CUI_ICON_SUN : CUI_ICON_MOON,
                               .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                    s->dark = !s->dark;
                    cui_set_theme(ui, s->dark ? CUI_THEME_DARK : CUI_THEME_LIGHT);
                    save_last(s);   /* 主题跟随记忆持久化 */
                }
                if (cui_button(ui, "打开图片", .icon = CUI_ICON_FOLDER_OPEN, .size = CUI_SIZE_SM)) {
                    char path[MAX_PATH];
                    cui_file_dialog_opts o = { 0 };
                    o.kind = CUI_FILE_OPEN;
                    if (cui_app_file_dialog(NULL, &o, path, sizeof path)) open_path(s, ui, path);
                }
            }

            /* 左列表 + 右查看器 */
            cui_row(ui, .gap = 12, .width = CUI_FILL, .height = CUI_FILL, .align = CUI_ALIGN_STRETCH) {
                cui_card(ui, .gap = 8, .width = CUI_PX(270), .pad = 10) {
                cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER) {
                    cui_label(ui, "文件夹里的图片");
                    cui_spacer(ui);
                    cui_text(ui, "Ctrl+←→", .size = 11, .color = CUI_COLOR_TEXT_SECONDARY);
                }
                    cui_scroll(ui, .id = "list", .width = CUI_FILL, .height = CUI_FILL, .gap = 2) {
                        for (int i = 0; i < s->count; i++) {
                            char size[24];
                            format_size(s->sizes[i], size, sizeof size);
                            cui_push_id_int(ui, i);
                            if (cui_list_item(ui, s->names[i], .icon = CUI_ICON_IMAGE,
                                              .trailing = size, .selected = i == s->sel)) {
                                s->sel = i;
                                load_sel(s, ui);
                            }
                            cui_pop_id(ui);
                        }
                        if (!s->count)
                            cui_empty_state(ui, "这里没有图片", .icon = CUI_ICON_FOLDER_OPEN,
                                            .description = "点“打开图片”选一个文件夹里的任意一张。");
                    }
                }
                cui_card(ui, .gap = 10, .width = CUI_FILL) {
                    if (s->tex && s->w) {
                        cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER) {
                            cui_text(ui, s->names[s->sel], .font = CUI_FONT_MEDIUM, .nowrap = true);
                            cui_spacer(ui);
                            cui_textf(ui, "%d x %d px", s->w, s->h);
                        }
                        cui_image_viewer(ui, "viewer", s->tex, s->w, s->h, &s->view,
                                         .width = CUI_FILL, .height = CUI_FILL, .checkerboard = true);
                    } else {
                        cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .justify = CUI_JUSTIFY_CENTER) {
                            cui_empty_state(ui, "没有打开的图片",
                                            .icon = CUI_ICON_IMAGE,
                                            .description = "点右上角“打开图片”，或重新启动时把 sample.png 放在 exe 旁边。");
                        }
                    }
                }
            }
        }
    }

    /* 底部状态栏 */
    cui_status_bar_begin(ui, "status", &(cui_status_bar_opts){ 0 });
    cui_status_bar_text(ui, "图片查看器");
    cui_status_bar_text(ui, "Ctrl+←/→ 或 PgUp/PgDn 切换，Home/End 首尾");
    cui_status_bar_text(ui, s->folder);
    cui_status_bar_spacer(ui);
    if (s->tex) {
        char dims[48];
        snprintf(dims, sizeof dims, "%d x %d", s->w, s->h);
        cui_status_bar_text(ui, dims);
    }
    {
        char pos[48];
        snprintf(pos, sizeof pos, "%d / %d", s->count ? s->sel + 1 : 0, s->count);
        cui_status_bar_text(ui, pos);
    }
    cui_status_bar_end(ui);
}

int main(int argc, char **argv) {
    static state s;
    s.dark = true;
    cui_app_desc desc = { .title = "图片查看器", .width = 1000, .height = 680,
                          .theme = CUI_THEME_DARK, .accent = CUI_ACCENT_BLUE };

    /* 开屏图优先级：命令行参数 > 上次的记忆 > exe 旁边的 sample.png */
    bool seeded = false;
    if (argc > 1) {
        snprintf(g_seed, sizeof g_seed, "%s", argv[1]);
        seeded = true;
    }
    snprintf(g_state_path, sizeof g_state_path, "%s", argv[0] ? argv[0] : "iv");
    {
        char *cut = strrchr(g_state_path, '\\');
        if (!cut) cut = strrchr(g_state_path, '/');
        if (cut) *cut = 0;
        snprintf(g_state_path, sizeof g_state_path, "%s\\viewer.state", g_state_path);
    }
    if (!seeded) {
        char last[MAX_PATH] = "";
        int theme = -1;
        FILE *f = fopen(g_state_path, "r");
        if (f) {
            char line[64];
            if (fgets(last, sizeof last, f)) {
                last[strcspn(last, "\r\n")] = 0;
                seeded = last[0] != 0;
            }
            /* 第二行：theme 0|1（旧版状态文件没有这行，保持默认深色） */
            if (fgets(line, sizeof line, f) && sscanf(line, "theme %d", &theme) == 1 && theme == 0)
                s.dark = false;
            fclose(f);
        }
        if (seeded) snprintf(g_seed, sizeof g_seed, "%s", last);
    }
    if (s.dark) desc.theme = CUI_THEME_DARK; else desc.theme = CUI_THEME_LIGHT;
    if (!seeded && argv[0]) {
        char exe[MAX_PATH] = ".";
        snprintf(exe, sizeof exe, "%s", argv[0]);
        char *cut = strrchr(exe, '\\');
        if (!cut) cut = strrchr(exe, '/');
        if (cut) *cut = 0;
        snprintf(g_seed, sizeof g_seed, "%s\\sample.png", exe);
    }

    return cui_app_run(&desc, frame, &s);
}
