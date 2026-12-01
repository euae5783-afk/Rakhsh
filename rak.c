#define _POSIX_C_SOURCE 200809L
/*
 * Rak Programming Language (زبان برنامه‌نویسی راک) - Core v4.1 PRO
 * Independent Native C Engine: Bilingual (Persian + English)
 * Features:
 *   - Pro Animated Web Engine (Neon, Glassmorphism, Particles/Galaxy/Matrix BG, 3D Hover, Scroll Reveal)
 *   - Natural Parenthesized Syntax: (نئون), رنگ(آبی), انیمیشن(شناور), پس_زمینه(کهکشان) + English equivalents
 *   - Native HTTP Server + Shared Hosting CGI Auto-Detection (cPanel/DirectAdmin/LiteSpeed)
 *   - Built-in AI/ML (Linear Regression, Neuron, Sigmoid, Tanh, Chatbox), 2D Game Engine, Key-Value DB, Lists
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <errno.h>
#include <time.h>
#include <stdint.h>

#define MAX_VARS 512
#define MAX_LISTS 64
#define MAX_LIST_ITEMS 256
#define MAX_ROUTES 128
#define MAX_STR 65536
#define MAX_LINES 4096
#define MAX_LINE_LEN 2048
#define RAK_MAX_LOOP 1000000
#define RAK_MAX_EXPR_DEPTH 128

typedef enum { VAL_NUM, VAL_STR } ValueType;

typedef struct {
    char name[64];
    ValueType type;
    double num_val;
    char str_val[MAX_STR];
} Variable;

typedef struct {
    char name[64];
    char items[MAX_LIST_ITEMS][256];
    int count;
} ListVar;

typedef struct {
    char path[128];
    char body[MAX_STR];
    char content_type[64];
    int is_native_page;
} Route;

static Variable vars[MAX_VARS];
static int var_count = 0;

static ListVar lists[MAX_LISTS];
static int list_count = 0;

static Route routes[MAX_ROUTES];
static int route_count = 0;

// --- Pro UI & Animation State ---
static int dark_theme = 1;
static int style_neon = 0;
static int style_glass = 1;
static int anim_float = 0;
static int anim_glow = 0;
static int anim_particles = 0;
static int anim_typing = 0;
static char bg_mode[32] = "gradient"; // gradient, galaxy, matrix, dark, light
static char accent_hex[32] = "#38bdf8";
static char accent2_hex[32] = "#a855f7";

static double model_w = 2.0, model_b = 1.0;
static int rak_had_error = 0;
static int rak_error_line = 0;

int run_script_file(const char *filename);

static int starts_with(const char *str, const char *prefix, char **after) {
    size_t len = strlen(prefix);
    if (strncmp(str, prefix, len) == 0) {
        if (after) *after = (char *)(str + len);
        return 1;
    }
    return 0;
}

static char *trim(char *str) {
    while (isspace((unsigned char)*str)) str++;
    if (*str == 0) return str;
    char *end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) end--;
    end[1] = '\0';
    return str;
}

static Variable *find_var(const char *name) {
    for (int i = 0; i < var_count; i++) {
        if (strcmp(vars[i].name, name) == 0) return &vars[i];
    }
    return NULL;
}

static void set_var_num(const char *name, double val) {
    Variable *v = find_var(name);
    if (!v && var_count < MAX_VARS) {
        v = &vars[var_count++];
        snprintf(v->name, sizeof(v->name), "%s", name);
    }
    if (v) { v->type = VAL_NUM; v->num_val = val; }
}

static void set_var_str(const char *name, const char *val) {
    Variable *v = find_var(name);
    if (!v && var_count < MAX_VARS) {
        v = &vars[var_count++];
        snprintf(v->name, sizeof(v->name), "%s", name);
    }
    if (v) { v->type = VAL_STR; snprintf(v->str_val, sizeof(v->str_val), "%s", val); }
}

// --- Lists ---
static ListVar *find_or_create_list(const char *name) {
    for (int i = 0; i < list_count; i++) {
        if (strcmp(lists[i].name, name) == 0) return &lists[i];
    }
    if (list_count < MAX_LISTS) {
        ListVar *l = &lists[list_count++];
        snprintf(l->name, sizeof(l->name), "%s", name);
        l->count = 0;
        return l;
    }
    return NULL;
}

static void list_push(const char *name, const char *item) {
    ListVar *l = find_or_create_list(name);
    if (l && l->count < MAX_LIST_ITEMS) {
        snprintf(l->items[l->count++], 256, "%s", item);
    }
}

// --- Key-Value Native DB ---
static void db_set(const char *key, const char *val) {
    FILE *fp = fopen("rak_db.dat", "a");
    if (!fp) return;
    fprintf(fp, "%s=%s\n", key, val);
    fclose(fp);
}

static void db_get(const char *key, char *out, size_t sz) {
    out[0] = '\0';
    FILE *fp = fopen("rak_db.dat", "r");
    if (!fp) return;
    char line[1024];
    size_t klen = strlen(key);
    while (fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = 0;
        if (strncmp(line, key, klen) == 0 && line[klen] == '=') {
            snprintf(out, sz, "%s", line + klen + 1);
        }
    }
    fclose(fp);
}

// --- Template Engine {{var}} ---
static void render_template(const char *tpl, char *out, size_t out_size) {
    size_t oi = 0;
    const char *p = tpl;
    while (*p && oi < out_size - 1) {
        if (p[0] == '{' && p[1] == '{') {
            const char *end = strstr(p + 2, "}}");
            if (end) {
                char vname[64];
                size_t len = (size_t)(end - (p + 2));
                if (len >= sizeof(vname)) len = sizeof(vname) - 1;
                memcpy(vname, p + 2, len);
                vname[len] = '\0';
                Variable *v = find_var(trim(vname));
                char val_buf[4096];
                if (v) {
                    if (v->type == VAL_STR) snprintf(val_buf, sizeof(val_buf), "%s", v->str_val);
                    else snprintf(val_buf, sizeof(val_buf), "%.4f", v->num_val);
                } else {
                    val_buf[0] = '\0';
                }
                size_t vlen = strlen(val_buf);
                if (oi + vlen >= out_size - 1) vlen = out_size - 1 - oi;
                memcpy(out + oi, val_buf, vlen);
                oi += vlen;
                p = end + 2;
                continue;
            }
        }
        out[oi++] = *p++;
    }
    out[oi] = '\0';
}

// --- Parenthesized & Quoted Extractors ---
static int extract_arg(const char *src, char *out, int max_len) {
    // Supports: ("text"), (text), or "text"
    const char *p = strchr(src, '(');
    if (p) {
        p++;
        const char *e = strrchr(p, ')');
        if (e && e > p) {
            int len = (int)(e - p);
            if (len >= max_len) len = max_len - 1;
            memcpy(out, p, len);
            out[len] = '\0';
            char *t = trim(out);
            size_t tl = strlen(t);
            if (tl >= 2 && t[0] == '"' && t[tl - 1] == '"') {
                t[tl - 1] = '\0';
                memmove(out, t + 1, tl - 1);
            } else if (t != out) {
                memmove(out, t, tl + 1);
            }
            return 1;
        }
    }
    const char *s = strchr(src, '"');
    if (!s) return 0;
    s++;
    const char *e = strrchr(s, '"');
    if (!e) return 0;
    int len = (int)(e - s);
    if (len >= max_len) len = max_len - 1;
    memcpy(out, s, len);
    out[len] = '\0';
    return 1;
}

static int extract_two_quoted(const char *src, char *o1, int m1, char *o2, int m2) {
    const char *s1 = strchr(src, '"'); if (!s1) return 0; s1++;
    const char *e1 = strchr(s1, '"'); if (!e1) return 0;
    int l1 = (int)(e1 - s1); if (l1 >= m1) l1 = m1 - 1; memcpy(o1, s1, l1); o1[l1] = '\0';
    const char *s2 = strchr(e1 + 1, '"'); if (!s2) return 0; s2++;
    const char *e2 = strrchr(s2, '"'); if (!e2) return 0;
    int l2 = (int)(e2 - s2); if (l2 >= m2) l2 = m2 - 1; memcpy(o2, s2, l2); o2[l2] = '\0'; return 1;
}

static void append_str(char *dst, size_t sz, const char *src) {
    size_t cur = strlen(dst);
    if (cur < sz - 1) snprintf(dst + cur, sz - cur, "%s", src);
}

// --- Color & Animation Config ---
static void apply_color(const char *c) {
    if (c[0] == '#') {
        snprintf(accent_hex, sizeof(accent_hex), "%s", c);
        return;
    }
    if (strstr(c, "ابی") || strstr(c, "آبی") || strstr(c, "blue")) {
        snprintf(accent_hex, sizeof(accent_hex), "#38bdf8");
        snprintf(accent2_hex, sizeof(accent2_hex), "#6366f1");
    } else if (strstr(c, "قرمز") || strstr(c, "red")) {
        snprintf(accent_hex, sizeof(accent_hex), "#fb7185");
        snprintf(accent2_hex, sizeof(accent2_hex), "#f43f5e");
    } else if (strstr(c, "سبز") || strstr(c, "green")) {
        snprintf(accent_hex, sizeof(accent_hex), "#34d399");
        snprintf(accent2_hex, sizeof(accent2_hex), "#10b981");
    } else if (strstr(c, "بنفش") || strstr(c, "purple")) {
        snprintf(accent_hex, sizeof(accent_hex), "#c084fc");
        snprintf(accent2_hex, sizeof(accent2_hex), "#8b5cf6");
    } else if (strstr(c, "طلایی") || strstr(c, "زرد") || strstr(c, "gold") || strstr(c, "yellow")) {
        snprintf(accent_hex, sizeof(accent_hex), "#fbbf24");
        snprintf(accent2_hex, sizeof(accent2_hex), "#f59e0b");
    } else if (strstr(c, "صورتی") || strstr(c, "pink")) {
        snprintf(accent_hex, sizeof(accent_hex), "#f472b6");
        snprintf(accent2_hex, sizeof(accent2_hex), "#ec4899");
    } else if (strstr(c, "فیروزه") || strstr(c, "cyan")) {
        snprintf(accent_hex, sizeof(accent_hex), "#22d3ee");
        snprintf(accent2_hex, sizeof(accent2_hex), "#06b6d4");
    } else if (strstr(c, "نارنجی") || strstr(c, "orange")) {
        snprintf(accent_hex, sizeof(accent_hex), "#fb923c");
        snprintf(accent2_hex, sizeof(accent2_hex), "#f97316");
    }
}

static void apply_animation(const char *a) {
    if (strstr(a, "همه") || strstr(a, "all")) {
        anim_float = 1; anim_glow = 1; anim_particles = 1; anim_typing = 1;
    }
    if (strstr(a, "شناور") || strstr(a, "float")) anim_float = 1;
    if (strstr(a, "نور") || strstr(a, "نئون") || strstr(a, "glow")) { anim_glow = 1; style_neon = 1; }
    if (strstr(a, "ذرات") || strstr(a, "ستاره") || strstr(a, "particles")) anim_particles = 1;
    if (strstr(a, "تایپ") || strstr(a, "typing")) anim_typing = 1;
}

static void apply_bg(const char *b) {
    if (strstr(b, "کهکشان") || strstr(b, "galaxy")) { snprintf(bg_mode, sizeof(bg_mode), "galaxy"); dark_theme = 1; anim_particles = 1; }
    else if (strstr(b, "ماتریکس") || strstr(b, "matrix")) { snprintf(bg_mode, sizeof(bg_mode), "matrix"); dark_theme = 1; }
    else if (strstr(b, "روشن") || strstr(b, "light")) { snprintf(bg_mode, sizeof(bg_mode), "light"); dark_theme = 0; }
    else if (strstr(b, "تاریک") || strstr(b, "dark")) { snprintf(bg_mode, sizeof(bg_mode), "dark"); dark_theme = 1; }
    else { snprintf(bg_mode, sizeof(bg_mode), "gradient"); dark_theme = 1; }
}

// --- AI & ML Engine ---
static double ai_relu(double x) { return x > 0.0 ? x : 0.0; }
static double ai_sigmoid(double x) { return 1.0 / (1.0 + exp(-x)); }
static double ai_tanh_fn(double x) { return tanh(x); }
static double ai_neuron(double x1, double x2, double w1, double w2, double b) { return ai_relu(x1*w1 + x2*w2 + b); }
static double ai_dot(double a1, double a2, double b1, double b2) { return a1*b1 + a2*b2; }

static void ai_train_linear(const double *xs, const double *ys, int n, int epochs, double lr, double *ow, double *ob) {
    double w = 0.0, b = 0.0;
    for (int ep = 0; ep < epochs && n > 0; ep++) {
        double dw = 0.0, db = 0.0;
        for (int i = 0; i < n; i++) {
            double err = (w*xs[i] + b) - ys[i];
            dw += (2.0/n)*err*xs[i];
            db += (2.0/n)*err;
        }
        w -= lr * dw; b -= lr * db;
    }
    *ow = w; *ob = b;
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

static void url_decode(const char *src, char *dst, size_t sz) {
    size_t i = 0;
    while (*src && i < sz - 1) {
        if (*src == '%' && src[1] && src[2]) {
            dst[i++] = (char)((hex_val(src[1]) << 4) | hex_val(src[2]));
            src += 3;
        } else if (*src == '+') { dst[i++] = ' '; src++; }
        else dst[i++] = *src++;
    }
    dst[i] = '\0';
}

static void ai_chat_reply(const char *msg, char *out, size_t sz) {
    if (strstr(msg, "سلام") || strstr(msg, "hi") || strstr(msg, "hello")) {
        snprintf(out, sz, "سلام! من هوش مصنوعی راک نسخه ۴ هستم. چطور می‌تونم کمکت کنم؟");
    } else if (strstr(msg, "راک") || strstr(msg, "rak")) {
        snprintf(out, sz, "راک (Rak v4.0) زبان برنامه‌نویسی مستقل و دوزبانه با موتور انیمیشن نئون، بازی‌سازی، هوش مصنوعی و پشتیبانی از هاست اشتراکی است.");
    } else if (strstr(msg, "پیشبینی") || strstr(msg, "predict")) {
        double x = 10.0; const char *p = msg;
        while (*p && !isdigit((unsigned char)*p)) p++;
        if (*p) x = atof(p);
        snprintf(out, sz, "پیش‌بینی مدل راک برای %.2f برابر است با: %.4f", x, model_w * x + model_b);
    } else {
        snprintf(out, sz, "پیام «%s» توسط هسته بومی راک v4 پردازش شد. می‌تونی درباره «راک» یا «پیشبینی 12» بپرسی!", msg);
    }
}

// --- Web Engine + Pro Animation Renderer ---
static void web_add_route(const char *path, const char *body, const char *ctype, int is_native) {
    for (int i = 0; i < route_count; i++) {
        if (strcmp(routes[i].path, path) == 0) {
            snprintf(routes[i].body, sizeof(routes[i].body), "%s", body);
            snprintf(routes[i].content_type, sizeof(routes[i].content_type), "%s", ctype);
            routes[i].is_native_page = is_native;
            return;
        }
    }
    if (route_count >= MAX_ROUTES) return;
    snprintf(routes[route_count].path, sizeof(routes[route_count].path), "%s", path);
    snprintf(routes[route_count].body, sizeof(routes[route_count].body), "%s", body);
    snprintf(routes[route_count].content_type, sizeof(routes[route_count].content_type), "%s", ctype);
    routes[route_count].is_native_page = is_native;
    route_count++;
}

static void wrap_native_page(const char *inner, char *out, size_t sz) {
    const char *bg = dark_theme ? "#050816" : "#f8fafc";
    const char *fg = dark_theme ? "#f1f5f9" : "#0f172a";
    const char *card_bg = style_glass
        ? (dark_theme ? "rgba(15,23,42,0.62)" : "rgba(255,255,255,0.75)")
        : (dark_theme ? "#111827" : "#ffffff");
    const char *border = dark_theme ? "rgba(255,255,255,0.12)" : "rgba(15,23,42,0.12)";
    const char *neon_shadow = style_neon ? "0 0 22px var(--acc), 0 0 48px rgba(56,189,248,0.22)" : "0 12px 32px rgba(0,0,0,0.28)";
    const char *text_glow = style_neon ? "0 0 18px var(--acc)" : "none";
    const char *float_anim = anim_float ? "animation:rkFloat 4s ease-in-out infinite;" : "";
    const char *glow_anim = (anim_glow || style_neon) ? "animation:rkPulse 2.8s ease-in-out infinite;" : "";

    const char *canvas_js = "";
    if (strcmp(bg_mode, "matrix") == 0) {
        canvas_js =
            "<canvas id='rk-bg'></canvas><script>"
            "const cv=document.getElementById('rk-bg'),cx=cv.getContext('2d');"
            "function rs(){cv.width=innerWidth;cv.height=innerHeight}rs();addEventListener('resize',rs);"
            "const cols=Math.floor(innerWidth/16),drops=Array(cols).fill(1);"
            "setInterval(()=>{cx.fillStyle='rgba(5,8,22,0.08)';cx.fillRect(0,0,cv.width,cv.height);"
            "cx.fillStyle=getComputedStyle(document.documentElement).getPropertyValue('--acc');cx.font='14px monospace';"
            "drops.forEach((y,i)=>{cx.fillText(String.fromCharCode(0x30A0+Math.random()*96),i*16,y*16);"
            "if(y*16>cv.height&&Math.random()>0.975)drops[i]=0;drops[i]++;});},45);</script>";
    } else if (anim_particles || strcmp(bg_mode, "galaxy") == 0 || style_neon) {
        canvas_js =
            "<canvas id='rk-bg'></canvas><script>"
            "const cv=document.getElementById('rk-bg'),cx=cv.getContext('2d');"
            "function rs(){cv.width=innerWidth;cv.height=innerHeight}rs();addEventListener('resize',rs);"
            "const pts=Array.from({length:65},()=>({x:Math.random()*innerWidth,y:Math.random()*innerHeight,"
            "vx:(Math.random()-.5)*.6,vy:(Math.random()-.5)*.6,r:Math.random()*2+1}));"
            "const acc=getComputedStyle(document.documentElement).getPropertyValue('--acc').trim();"
            "function loop(){cx.clearRect(0,0,cv.width,cv.height);pts.forEach((p,i)=>{p.x+=p.vx;p.y+=p.vy;"
            "if(p.x<0||p.x>cv.width)p.vx*=-1;if(p.y<0||p.y>cv.height)p.vy*=-1;"
            "cx.beginPath();cx.arc(p.x,p.y,p.r,0,6.28);cx.fillStyle=acc;cx.fill();"
            "for(let j=i+1;j<pts.length;j++){const d=Math.hypot(p.x-pts[j].x,p.y-pts[j].y);"
            "if(d<120){cx.strokeStyle=acc+'33';cx.lineWidth=1;cx.beginPath();cx.moveTo(p.x,p.y);cx.lineTo(pts[j].x,pts[j].y);cx.stroke();}}});"
            "requestAnimationFrame(loop);}loop();</script>";
    }

    snprintf(out, sz,
        "<!DOCTYPE html><html lang='fa' dir='rtl'><head><meta charset='UTF-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1.0'><title>Rak v4.0 Pro</title>"
        "<style>"
        ":root{--acc:%s;--acc2:%s;--bg:%s;--fg:%s;--card:%s;--brd:%s}"
        "*{box-sizing:border-box}html{scroll-behavior:smooth}"
        "body{margin:0;font-family:system-ui,-apple-system,Tahoma,sans-serif;background:var(--bg);color:var(--fg);line-height:1.8;overflow-x:hidden;min-height:100vh}"
        "#rk-bg{position:fixed;inset:0;z-index:-1;pointer-events:none;opacity:.75}"
        ".rk-aura{position:fixed;top:-180px;left:50%%;transform:translateX(-50%%);width:760px;height:420px;"
        "background:radial-gradient(circle,var(--acc) 0%%,var(--acc2) 40%%,transparent 72%%);filter:blur(95px);opacity:.26;z-index:-1;pointer-events:none}"
        ".rk-nav{position:sticky;top:0;z-index:50;backdrop-filter:blur(16px);background:var(--card);border-bottom:1px solid var(--brd);"
        "padding:14px 24px;display:flex;align-items:center;justify-content:space-between;flex-wrap:wrap;gap:12px}"
        ".rk-brand{font-size:1.3rem;font-weight:900;background:linear-gradient(90deg,var(--acc),var(--acc2));-webkit-background-clip:text;-webkit-text-fill-color:transparent}"
        ".rk-links{display:flex;gap:16px;flex-wrap:wrap}.rk-links a{color:var(--fg);text-decoration:none;font-weight:600;opacity:.85;transition:.25s}"
        ".rk-links a:hover{color:var(--acc);opacity:1;text-shadow:%s}"
        ".rk-wrap{max-width:1020px;margin:0 auto;padding:28px 18px 60px}"
        ".rk-hero{text-align:center;padding:56px 20px 44px;border-radius:24px;background:var(--card);backdrop-filter:blur(16px);"
        "border:1px solid var(--brd);box-shadow:%s;margin-bottom:28px;%s}"
        ".rk-hero h1{font-size:clamp(2rem,5vw,3.3rem);margin:0 0 14px;background:linear-gradient(90deg,var(--acc),var(--acc2),var(--acc));"
        "background-size:200%% auto;-webkit-background-clip:text;-webkit-text-fill-color:transparent;animation:rkShine 4s linear infinite;text-shadow:%s}"
        ".rk-hero p{max-width:680px;margin:0 auto 24px;font-size:1.12rem;opacity:.88}"
        ".rk-h1{color:var(--acc);font-size:2.1rem;margin:18px 0 10px;text-shadow:%s}"
        ".rk-sub{opacity:.82;font-size:1.05rem;margin:0 0 22px}"
        ".rk-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:18px;margin:20px 0}"
        ".rk-card{background:var(--card);backdrop-filter:blur(16px);border:1px solid var(--brd);border-radius:18px;padding:22px;margin:14px 0;"
        "transition:transform .35s cubic-bezier(.2,.8,.2,1),box-shadow .35s,border-color .35s;opacity:0;transform:translateY(26px)}"
        ".rk-card.show{opacity:1;transform:translateY(0)}"
        ".rk-card:hover{transform:translateY(-8px) scale(1.015);border-color:var(--acc);box-shadow:%s}"
        ".rk-card h3{margin:0 0 8px;color:var(--acc);font-size:1.2rem}"
        ".rk-stat{display:inline-block;min-width:160px;text-align:center;background:var(--card);backdrop-filter:blur(14px);"
        "border:1px solid var(--brd);border-radius:16px;padding:18px 22px;margin:8px;transition:.3s}"
        ".rk-stat:hover{border-color:var(--acc);transform:translateY(-5px);box-shadow:%s}"
        ".rk-stat .num{font-size:2rem;font-weight:900;color:var(--acc);text-shadow:%s}"
        ".rk-btn{display:inline-block;background:linear-gradient(135deg,var(--acc),var(--acc2));color:#fff;padding:12px 26px;"
        "border-radius:12px;text-decoration:none;font-weight:bold;margin:8px 6px;border:none;cursor:pointer;"
        "transition:transform .25s,box-shadow .25s;box-shadow:0 6px 20px rgba(0,0,0,.25);%s}"
        ".rk-btn:hover{transform:translateY(-3px) scale(1.04);box-shadow:0 0 26px var(--acc)}"
        ".rk-code{background:rgba(2,6,23,.85);border:1px solid var(--brd);border-radius:14px;padding:16px;font-family:monospace;"
        "overflow-x:auto;margin:16px 0;color:var(--acc);direction:ltr;text-align:left}"
        ".rk-hr{border:none;border-top:1px solid var(--brd);margin:28px 0}"
        ".rk-foot{margin-top:46px;font-size:.88rem;opacity:.65;text-align:center}"
        ".chat-box{height:340px;overflow-y:auto;background:var(--card);backdrop-filter:blur(16px);border:1px solid var(--brd);border-radius:18px;padding:16px;display:flex;flex-direction:column;gap:10px}"
        ".msg{max-width:82%%;padding:11px 15px;border-radius:14px}.msg.user{align-self:flex-start;background:linear-gradient(135deg,var(--acc),var(--acc2));color:#fff}"
        ".msg.bot{align-self:flex-end;background:rgba(148,163,184,.18)}"
        ".chat-bar{display:flex;gap:8px;margin-top:12px}.chat-bar input{flex:1;padding:13px 16px;border-radius:12px;border:1px solid var(--brd);background:var(--card);color:var(--fg);outline:none}"
        "canvas.rk-game{display:block;margin:16px auto;background:#020617;border:2px solid var(--acc);border-radius:14px;box-shadow:0 0 24px var(--acc);max-width:100%%}"
        "@keyframes rkFloat{0%%,100%%{transform:translateY(0)}50%%{transform:translateY(-10px)}}"
        "@keyframes rkShine{to{background-position:200%% center}}"
        "@keyframes rkPulse{0%%,100%%{box-shadow:0 0 12px var(--acc)}50%%{box-shadow:0 0 28px var(--acc)}}"
        "</style></head><body><div class='rk-aura'></div>%s<div class='rk-wrap'>%s"
        "<div class='rk-foot'>Powered by Rak (.rak) Pro Engine v4.0</div></div>"
        "<script>"
        "const obs=new IntersectionObserver(es=>es.forEach(e=>{if(e.isIntersecting)e.target.classList.add('show')}),{threshold:.08});"
        "document.querySelectorAll('.rk-card').forEach(el=>obs.observe(el));"
        "</script></body></html>",
        accent_hex, accent2_hex, bg, fg, card_bg, border,
        text_glow, neon_shadow, float_anim, text_glow, text_glow,
        neon_shadow, neon_shadow, text_glow, glow_anim,
        canvas_js, inner);
}

static void handle_http_request(const char *full_path, const char *query, char *resp, size_t resp_sz, const char **out_ctype, const char **out_status) {
    static char rendered[MAX_STR * 2];
    *out_ctype = "text/html; charset=UTF-8";
    *out_status = "404 Not Found";

    if (strcmp(full_path, "/api/chat") == 0) {
        *out_status = "200 OK";
        *out_ctype = "application/json; charset=UTF-8";
        char decoded[1024] = {0}, reply[2048] = {0};
        const char *qparam = strstr(query, "q=");
        if (qparam) url_decode(qparam + 2, decoded, sizeof(decoded));
        ai_chat_reply(decoded, reply, sizeof(reply));
        snprintf(resp, resp_sz, "{\"reply\":\"%s\"}", reply);
        return;
    }

    snprintf(resp, resp_sz, "<h1 style='text-align:center;font-family:sans-serif'>404 - Page Not Found | صفحه پیدا نشد</h1>");
    for (int i = 0; i < route_count; i++) {
        if (strcmp(routes[i].path, full_path) == 0) {
            *out_status = "200 OK";
            *out_ctype = routes[i].content_type;
            render_template(routes[i].body, rendered, sizeof(rendered));
            if (routes[i].is_native_page) wrap_native_page(rendered, resp, resp_sz);
            else snprintf(resp, resp_sz, "%s", rendered);
            break;
        }
    }
}

static void web_serve_cgi(void) {
    const char *path_info = getenv("PATH_INFO");
    const char *query = getenv("QUERY_STRING");
    if (!path_info || !*path_info) path_info = "/";
    if (!query) query = "";
    static char resp[MAX_STR * 2 + 4096];
    const char *ctype = "text/html; charset=UTF-8", *status = "200 OK";
    handle_http_request(path_info, query, resp, sizeof(resp), &ctype, &status);
    printf("Status: %s\r\nContent-Type: %s\r\n\r\n%s", status, ctype, resp);
    fflush(stdout);
}

static void web_serve(int port) {
    if (getenv("GATEWAY_INTERFACE") != NULL) { web_serve_cgi(); return; }
    int sfd = socket(AF_INET, SOCK_STREAM, 0), opt = 1;
    setsockopt(sfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET; addr.sin_addr.s_addr = INADDR_ANY; addr.sin_port = htons(port);
    if (bind(sfd, (struct sockaddr *)&addr, sizeof(addr)) < 0) { perror("[RakWeb] Bind error"); return; }
    listen(sfd, 32);
    printf("\n[RakWeb v4.0 PRO] Running! Open Chrome: http://localhost:%d (Routes: %d)\n", port, route_count);
    fflush(stdout);

    while (1) {
        int cfd = accept(sfd, NULL, NULL);
        if (cfd < 0) continue;
        char req[4096] = {0}, method[16] = {0}, full_path[1024] = {0}, query[1024] = {0};
        if (read(cfd, req, sizeof(req) - 1) > 0) sscanf(req, "%15s %1023s", method, full_path);
        char *q = strchr(full_path, '?');
        if (q) { *q = '\0'; snprintf(query, sizeof(query), "%s", q + 1); }

        static char resp[MAX_STR * 2 + 4096];
        const char *ctype, *status;
        handle_http_request(full_path, query, resp, sizeof(resp), &ctype, &status);

        char hdr[512];
        int hlen = snprintf(hdr, sizeof(hdr),
            "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nServer: RakWeb/4.1\r\nConnection: close\r\n\r\n",
            status, ctype, strlen(resp));
        ssize_t w1 = write(cfd, hdr, hlen);
        ssize_t w2 = write(cfd, resp, strlen(resp));
        (void)w1; (void)w2;
        close(cfd);
    }
}

// --- Math & Logic Evaluator (RAK 4.1: precedence-aware recursive-descent parser) ---
typedef struct {
    const char *src;
    size_t pos;
    int depth;
    int failed;
} RakExpr;

static void expr_skip(RakExpr *p) {
    while (p->src[p->pos] && isspace((unsigned char)p->src[p->pos])) p->pos++;
}
static int expr_take(RakExpr *p, const char *tok) {
    expr_skip(p); size_t n = strlen(tok);
    if (strncmp(p->src + p->pos, tok, n) == 0) { p->pos += n; return 1; }
    return 0;
}
static void expr_error(RakExpr *p) { p->failed = 1; }
static double expr_or(RakExpr *p);

static double expr_primary(RakExpr *p) {
    expr_skip(p);
    if (++p->depth > RAK_MAX_EXPR_DEPTH) { expr_error(p); p->depth--; return 0; }
    double result = 0.0;
    if (expr_take(p, "(")) {
        result = expr_or(p);
        if (!expr_take(p, ")")) expr_error(p);
    } else {
        expr_skip(p);
        size_t st = p->pos;
        if (p->src[p->pos] == '"' || p->src[p->pos] == '\'') {
            char q = p->src[p->pos++]; st = p->pos;
            while (p->src[p->pos] && p->src[p->pos] != q) p->pos++;
            if (!p->src[p->pos]) expr_error(p); else p->pos++;
            result = 0;
        } else if (isdigit((unsigned char)p->src[p->pos]) || p->src[p->pos] == '.') {
            char *ep = NULL; errno = 0;
            result = strtod(p->src + p->pos, &ep);
            if (ep == p->src + p->pos || errno == ERANGE) expr_error(p);
            else p->pos = (size_t)(ep - p->src);
        } else if (isalpha((unsigned char)p->src[p->pos]) || p->src[p->pos] == '_' || (unsigned char)p->src[p->pos] >= 128) {
            char name[128]; size_t n = 0;
            while (p->src[p->pos] && (isalnum((unsigned char)p->src[p->pos]) || p->src[p->pos] == '_' || (unsigned char)p->src[p->pos] >= 128)) {
                if (n + 1 < sizeof(name)) name[n++] = p->src[p->pos];
                p->pos++;
            }
            name[n] = 0;
            if (strcmp(name,"pi")==0 || strcmp(name,"PI")==0) result = 3.14159265358979323846;
            else if (strcmp(name,"e")==0) result = 2.71828182845904523536;
            else if (strcmp(name,"true")==0 || strcmp(name,"درست")==0) result = 1;
            else if (strcmp(name,"false")==0 || strcmp(name,"نادرست")==0) result = 0;
            else {
                expr_skip(p);
                if (expr_take(p,"(")) {
                    double a=0,b=0,c=0,d=0,bias=0; int argc=0;
                    if (!expr_take(p,")")) {
                        do {
                            double v=expr_or(p);
                            if (argc==0) a=v; else if(argc==1)b=v; else if(argc==2)c=v; else if(argc==3)d=v; else if(argc==4)bias=v;
                            argc++;
                        } while (expr_take(p,","));
                        if (!expr_take(p,")")) expr_error(p);
                    }
                    if ((!strcmp(name,"sqrt")||!strcmp(name,"جذر")) && argc==1) result = a < 0 ? (expr_error(p),0) : sqrt(a);
                    else if ((!strcmp(name,"abs")||!strcmp(name,"قدر_مطلق")) && argc==1) result=fabs(a);
                    else if (!strcmp(name,"sin") && argc==1) result=sin(a);
                    else if (!strcmp(name,"cos") && argc==1) result=cos(a);
                    else if (!strcmp(name,"tan") && argc==1) result=tan(a);
                    else if (!strcmp(name,"log") && argc==1) result=a>0?log(a):(expr_error(p),0);
                    else if (!strcmp(name,"log10") && argc==1) result=a>0?log10(a):(expr_error(p),0);
                    else if (!strcmp(name,"exp") && argc==1) result=exp(a);
                    else if (!strcmp(name,"floor") && argc==1) result=floor(a);
                    else if (!strcmp(name,"ceil") && argc==1) result=ceil(a);
                    else if (!strcmp(name,"round") && argc==1) result=round(a);
                    else if (!strcmp(name,"min") && argc==2) result=fmin(a,b);
                    else if (!strcmp(name,"max") && argc==2) result=fmax(a,b);
                    else if (!strcmp(name,"pow") && argc==2) result=pow(a,b);
                    else if ((!strcmp(name,"sigmoid")||!strcmp(name,"سیگموئید")) && argc==1) result=ai_sigmoid(a);
                    else if ((!strcmp(name,"relu")||!strcmp(name,"رلو")) && argc==1) result=ai_relu(a);
                    else if ((!strcmp(name,"tanh")||!strcmp(name,"تانه")) && argc==1) result=ai_tanh_fn(a);
                    else if ((!strcmp(name,"neuron")||!strcmp(name,"نورون")) && argc==5) result=ai_neuron(a,b,c,d,bias);
                    else if ((!strcmp(name,"dot")||!strcmp(name,"ضرب_داخلی")) && argc==4) result=ai_dot(a,b,c,d);
                    else if ((!strcmp(name,"predict")||!strcmp(name,"پیشبینی")) && argc==1) result=model_w*a+model_b;
                    else { expr_error(p); result=0; }
                } else {
                    Variable *v=find_var(name);
                    if (v && v->type==VAL_NUM) result=v->num_val;
                    else { expr_error(p); result=0; }
                }
            }
        } else { (void)st; expr_error(p); }
    }
    p->depth--;
    return result;
}
static double expr_unary(RakExpr *p) {
    if (expr_take(p,"+")) return expr_unary(p);
    if (expr_take(p,"-")) return -expr_unary(p);
    if (expr_take(p,"!")) return !expr_unary(p);
    return expr_primary(p);
}
static double expr_power(RakExpr *p) {
    double a=expr_unary(p);
    if (expr_take(p,"^")) return pow(a,expr_power(p));
    return a;
}
static double expr_mul(RakExpr *p) {
    double v=expr_power(p);
    for (;;) {
        if (expr_take(p,"*")) v*=expr_power(p);
        else if (expr_take(p,"/")) { double d=expr_power(p); if(d==0){expr_error(p);v=0;}else v/=d; }
        else if (expr_take(p,"%")) { double d=expr_power(p); if(d==0){expr_error(p);v=0;}else v=fmod(v,d); }
        else break;
    }
    return v;
}
static double expr_add(RakExpr *p) {
    double v=expr_mul(p);
    for (;;) { if(expr_take(p,"+")) v+=expr_mul(p); else if(expr_take(p,"-")) v-=expr_mul(p); else break; }
    return v;
}
static double expr_compare(RakExpr *p) {
    double v=expr_add(p);
    if(expr_take(p,">=")) return v>=expr_add(p);
    if(expr_take(p,"<=")) return v<=expr_add(p);
    if(expr_take(p,"==")) return fabs(v-expr_add(p))<1e-9;
    if(expr_take(p,"!=")) return fabs(v-expr_add(p))>=1e-9;
    if(expr_take(p,">")) return v>expr_add(p);
    if(expr_take(p,"<")) return v<expr_add(p);
    return v;
}
static double expr_and(RakExpr *p) {
    double v=expr_compare(p);
    while(expr_take(p,"&&")) { double r=expr_compare(p); v=(v!=0 && r!=0); }
    return v;
}
static double expr_or(RakExpr *p) {
    double v=expr_and(p);
    while(expr_take(p,"||")) { double r=expr_and(p); v=(v!=0 || r!=0); }
    return v;
}
static double eval_num(const char *expr) {
    RakExpr p={expr,0,0,0};
    double v=expr_or(&p); expr_skip(&p);
    if (p.src[p.pos] != '\0') p.failed=1;
    if (p.failed || !isfinite(v)) {
        fprintf(stderr,"[RAK Error] Invalid expression: %s\n",expr);
        rak_had_error=1; return 0.0;
    }
    return v;
}
static int eval_cond(const char *cond) { return eval_num(cond)!=0.0; }

static int is_end(const char *s) { return strcmp(s, "end") == 0 || strcmp(s, "پایان") == 0; }

static int find_end(char (*lines)[MAX_LINE_LEN], int start, int total) {
    int depth = 1;
    for (int i = start; i < total; i++) {
        char tmp[MAX_LINE_LEN]; snprintf(tmp, sizeof(tmp), "%s", lines[i]); char *s = trim(tmp);
        if (starts_with(s,"if ",NULL)||starts_with(s,"اگر ",NULL)||
            starts_with(s,"repeat ",NULL)||starts_with(s,"تکرار ",NULL)||
            starts_with(s,"while ",NULL)||starts_with(s,"تا_وقتی ",NULL)||
            starts_with(s,"page ",NULL)||starts_with(s,"صفحه ",NULL)) depth++;
        else if (is_end(s) && --depth == 0) return i;
    }
    return total - 1;
}

// --- Pro Page Builder ---
static void build_page(char (*lines)[MAX_LINE_LEN], int start, int end, const char *route_path) {
    static char pb[MAX_STR]; pb[0] = '\0';
    for (int i = start; i <= end; i++) {
        char buf[MAX_LINE_LEN], p1[1024], p2[1024], el[6144], *rest = NULL;
        snprintf(buf, sizeof(buf), "%s", lines[i]); char *s = trim(buf);
        if (!*s || s[0]=='#' || (s[0]=='/' && s[1]=='/')) continue;

        if (starts_with(s,"navbar ",&rest)||starts_with(s,"منو ",&rest)) {
            if (extract_two_quoted(rest,p1,sizeof(p1),p2,sizeof(p2))) {
                snprintf(el,sizeof(el),"<nav class='rk-nav'><div class='rk-brand'>%s</div><div class='rk-links'>",p1);
                append_str(pb,sizeof(pb),el);
                char tmp_links[1024]; snprintf(tmp_links,sizeof(tmp_links),"%s",p2);
                for (char *tok=strtok(tmp_links,","); tok; tok=strtok(NULL,",")) {
                    char *colon = strchr(tok,':');
                    if (colon) {
                        *colon = '\0';
                        snprintf(el,sizeof(el),"<a href='%s'>%s</a>",trim(colon+1),trim(tok));
                        append_str(pb,sizeof(pb),el);
                    }
                }
                append_str(pb,sizeof(pb),"</div></nav>");
            }
        } else if (starts_with(s,"hero ",&rest)||starts_with(s,"هیرو ",&rest)) {
            if (extract_two_quoted(rest,p1,sizeof(p1),p2,sizeof(p2))) {
                snprintf(el,sizeof(el),"<section class='rk-hero'><h1>%s</h1><p>%s</p></section>",p1,p2);
                append_str(pb,sizeof(pb),el);
            }
        } else if (starts_with(s,"stat ",&rest)||starts_with(s,"آمار ",&rest)) {
            if (extract_two_quoted(rest,p1,sizeof(p1),p2,sizeof(p2))) {
                snprintf(el,sizeof(el),"<div class='rk-stat'><div class='num'>%s</div><div>%s</div></div>",p1,p2);
                append_str(pb,sizeof(pb),el);
            }
        } else if (starts_with(s,"title ",&rest)||starts_with(s,"عنوان ",&rest)) {
            if (extract_arg(rest,p1,sizeof(p1))) { snprintf(el,sizeof(el),"<h1 class='rk-h1'>%s</h1>",p1); append_str(pb,sizeof(pb),el); }
        } else if (starts_with(s,"subtitle ",&rest)||starts_with(s,"زیرعنوان ",&rest)) {
            if (extract_arg(rest,p1,sizeof(p1))) { snprintf(el,sizeof(el),"<p class='rk-sub'>%s</p>",p1); append_str(pb,sizeof(pb),el); }
        } else if (starts_with(s,"text ",&rest)||starts_with(s,"متن ",&rest)) {
            if (extract_arg(rest,p1,sizeof(p1))) { snprintf(el,sizeof(el),"<p>%s</p>",p1); append_str(pb,sizeof(pb),el); }
        } else if (starts_with(s,"card ",&rest)||starts_with(s,"کارت ",&rest)) {
            if (extract_two_quoted(rest,p1,sizeof(p1),p2,sizeof(p2))) { snprintf(el,sizeof(el),"<div class='rk-card'><h3>%s</h3><p>%s</p></div>",p1,p2); append_str(pb,sizeof(pb),el); }
        } else if (starts_with(s,"button ",&rest)||starts_with(s,"دکمه ",&rest)) {
            if (extract_two_quoted(rest,p1,sizeof(p1),p2,sizeof(p2))) { snprintf(el,sizeof(el),"<a class='rk-btn' href='%s'>%s</a>",p2,p1); append_str(pb,sizeof(pb),el); }
        } else if (starts_with(s,"code ",&rest)||starts_with(s,"کد ",&rest)) {
            if (extract_arg(rest,p1,sizeof(p1))) { snprintf(el,sizeof(el),"<div class='rk-code'>%s</div>",p1); append_str(pb,sizeof(pb),el); }
        } else if (starts_with(s,"chatbox ",&rest)||starts_with(s,"چت_باکس ",&rest)) {
            if (extract_arg(rest,p1,sizeof(p1))) {
                snprintf(el,sizeof(el),
                    "<div id='box' class='chat-box'><div class='msg bot'>سلام! من هوش مصنوعی راک v4 هستم. بپرس!</div></div>"
                    "<form class='chat-bar' onsubmit='sendMsg(event)'><input id='inp' placeholder='%s' autocomplete='off'/><button class='rk-btn' type='submit'>ارسال</button></form>"
                    "<script>async function sendMsg(e){e.preventDefault();const inp=document.getElementById('inp'),box=document.getElementById('box'),txt=inp.value.trim();if(!txt)return;"
                    "box.innerHTML+=`<div class='msg user'>${txt}</div>`;inp.value='';box.scrollTop=box.scrollHeight;"
                    "const r=await fetch('/api/chat?q='+encodeURIComponent(txt));const d=await r.json();"
                    "box.innerHTML+=`<div class='msg bot'>${d.reply}</div>`;box.scrollTop=box.scrollHeight;}</script>", p1);
                append_str(pb,sizeof(pb),el);
            }
        } else if (strcmp(s,"game_3d")==0 || strcmp(s,"بازی_سه_بعدی")==0) {
            snprintf(el,sizeof(el),
                "<div class='rk-card'><h2>RAK 3D Playground</h2><p>حرکت: WASD یا کلیدهای جهت‌دار | پرش: Space</p>"
                "<div id='rak3d' style='height:480px;width:100%%;overflow:hidden;border-radius:16px;background:#020617'></div></div>"
                "<script type='module'>import * as THREE from 'https://cdn.jsdelivr.net/npm/three@0.160.0/build/three.module.js';"
                "const host=document.getElementById('rak3d');const scene=new THREE.Scene();scene.background=new THREE.Color(0x071226);"
                "scene.fog=new THREE.Fog(0x071226,12,42);const camera=new THREE.PerspectiveCamera(65,host.clientWidth/host.clientHeight,.1,100);"
                "camera.position.set(0,5,9);const renderer=new THREE.WebGLRenderer({antialias:true});renderer.setPixelRatio(Math.min(devicePixelRatio,2));"
                "renderer.setSize(host.clientWidth,host.clientHeight);host.appendChild(renderer.domElement);"
                "scene.add(new THREE.HemisphereLight(0xbad7ff,0x263044,2));const sun=new THREE.DirectionalLight(0xffffff,2);sun.position.set(5,10,5);scene.add(sun);"
                "const floor=new THREE.Mesh(new THREE.PlaneGeometry(80,80),new THREE.MeshStandardMaterial({color:0x172b3f,roughness:.9}));floor.rotation.x=-Math.PI/2;scene.add(floor);"
                "const grid=new THREE.GridHelper(80,80,0x38bdf8,0x29445c);grid.position.y=.015;scene.add(grid);"
                "const player=new THREE.Mesh(new THREE.BoxGeometry(1,1.6,1),new THREE.MeshStandardMaterial({color:0x38bdf8,metalness:.2,roughness:.3}));player.position.y=.8;scene.add(player);"
                "const gems=[];for(let i=0;i<12;i++){const g=new THREE.Mesh(new THREE.IcosahedronGeometry(.35,1),new THREE.MeshStandardMaterial({color:0xfbbf24,emissive:0x553300,metalness:.4,roughness:.2}));"
                "g.position.set((Math.random()-.5)*24,.65,(Math.random()-.5)*24);scene.add(g);gems.push(g);}"
                "const keys={};addEventListener('keydown',e=>keys[e.key.toLowerCase()]=true);addEventListener('keyup',e=>keys[e.key.toLowerCase()]=false);"
                "let vy=0,score=0;const label=document.createElement('b');label.textContent='امتیاز: 0';label.style.cssText='position:absolute;z-index:2;color:white;padding:10px';host.style.position='relative';host.appendChild(label);"
                "function resize(){const w=host.clientWidth,h=host.clientHeight;camera.aspect=w/h;camera.updateProjectionMatrix();renderer.setSize(w,h);}addEventListener('resize',resize);"
                "function tick(){requestAnimationFrame(tick);const speed=.12;if(keys.w||keys.arrowup)player.position.z-=speed;if(keys.s||keys.arrowdown)player.position.z+=speed;"
                "if(keys.a||keys.arrowleft)player.position.x-=speed;if(keys.d||keys.arrowright)player.position.x+=speed;"
                "if(keys.space&&player.position.y<=.81)vy=.22;vy-=.009;player.position.y=Math.max(.8,player.position.y+vy);if(player.position.y===.8)vy=0;"
                "camera.position.x+=(player.position.x-camera.position.x)*.06;camera.position.z+=(player.position.z+8-camera.position.z)*.06;camera.lookAt(player.position);"
                "for(let i=gems.length-1;i>=0;i--){const g=gems[i];g.rotation.y+=.035;g.rotation.x+=.02;if(g.position.distanceTo(player.position)<1){scene.remove(g);gems.splice(i,1);label.textContent='امتیاز: '+(++score);}}renderer.render(scene,camera);}tick();</script>");
            append_str(pb,sizeof(pb),el);
        } else if (starts_with(s,"game_snake",&rest)||starts_with(s,"بازی_مار",&rest)) {
            snprintf(el,sizeof(el),
                "<div style='text-align:center'><h3>امتیاز: <span id='sc'>0</span></h3>"
                "<canvas id='gc' class='rk-game' width='320' height='320'></canvas>"
                "<div><button class='rk-btn' onclick='dx=0;dy=-16'>بالا</button><br>"
                "<button class='rk-btn' onclick='dx=16;dy=0'>راست</button>"
                "<button class='rk-btn' onclick='dx=-16;dy=0'>چپ</button><br>"
                "<button class='rk-btn' onclick='dx=0;dy=16'>پایین</button></div></div>"
                "<script>const c=document.getElementById('gc'),ctx=c.getContext('2d');let s=[{x:160,y:160}],dx=16,dy=0,f={x:80,y:80},sc=0;"
                "document.addEventListener('keydown',e=>{if(e.key=='ArrowUp'){dx=0;dy=-16}if(e.key=='ArrowDown'){dx=0;dy=16}if(e.key=='ArrowLeft'){dx=-16;dy=0}if(e.key=='ArrowRight'){dx=16;dy=0}});"
                "setInterval(()=>{let h={x:(s[0].x+dx+320)%%320,y:(s[0].y+dy+320)%%320};s.unshift(h);"
                "if(h.x==f.x&&h.y==f.y){sc+=10;document.getElementById('sc').innerText=sc;f={x:Math.floor(Math.random()*20)*16,y:Math.floor(Math.random()*20)*16};}else s.pop();"
                "ctx.fillStyle='#020617';ctx.fillRect(0,0,320,320);ctx.fillStyle='#f43f5e';ctx.fillRect(f.x,f.y,14,14);"
                "ctx.fillStyle='#38bdf8';s.forEach(p=>ctx.fillRect(p.x,p.y,14,14));},130);</script>");
            append_str(pb,sizeof(pb),el);
        } else if (strcmp(s,"divider")==0||strcmp(s,"خط")==0) {
            append_str(pb,sizeof(pb),"<hr class='rk-hr'>");
        }
    }
    web_add_route(route_path, pb, "text/html; charset=UTF-8", 1);
}

// --- Core VM Execution ---
static void exec_block(char (*lines)[MAX_LINE_LEN], int start, int end) {
    for (int i = start; i <= end; i++) {
        char buf[MAX_LINE_LEN], *rest = NULL;
        snprintf(buf, sizeof(buf), "%s", lines[i]);
        char *s = trim(buf);
        if (!*s || s[0]=='#' || (s[0]=='/' && s[1]=='/') || is_end(s)) continue;

        // Pro Style & Animation Directives: (نئون), (شیشه), رنگ(ابی), انیمیشن(شناور), پس_زمینه(کهکشان)
        if (strcmp(s,"(نئون)")==0 || strcmp(s,"نئون")==0 || strcmp(s,"(neon)")==0 || strcmp(s,"neon")==0) {
            style_neon = 1; anim_glow = 1;
        } else if (strcmp(s,"(شیشه)")==0 || strcmp(s,"شیشه")==0 || strcmp(s,"(glass)")==0 || strcmp(s,"glass")==0) {
            style_glass = 1;
        } else if (starts_with(s,"رنگ",&rest) || starts_with(s,"color",&rest)) {
            char arg[64]; if (extract_arg(rest,arg,sizeof(arg))) apply_color(arg);
        } else if (starts_with(s,"انیمیشن",&rest) || starts_with(s,"anim",&rest)) {
            char arg[64]; if (extract_arg(rest,arg,sizeof(arg))) apply_animation(arg);
        } else if (starts_with(s,"پس_زمینه",&rest) || starts_with(s,"bg",&rest) || starts_with(s,"theme",&rest) || starts_with(s,"تم",&rest)) {
            char arg[64]; if (extract_arg(rest,arg,sizeof(arg))) apply_bg(arg);
        } else if (starts_with(s,"import ",&rest)||starts_with(s,"افزودن ",&rest)) {
            char lp[256]; if (extract_arg(rest,lp,sizeof(lp))) run_script_file(lp);
        } else if (starts_with(s,"page ",&rest)||starts_with(s,"صفحه ",&rest)) {
            char rp[128]; int be = find_end(lines,i+1,end+1);
            if (extract_arg(rest,rp,sizeof(rp))) build_page(lines,i+1,be-1,rp);
            i = be;
        } else if (starts_with(s,"if ",&rest)||starts_with(s,"اگر ",&rest)) {
            int be = find_end(lines,i+1,end+1);
            if (eval_cond(rest)) exec_block(lines,i+1,be-1);
            i = be;
        } else if (starts_with(s,"repeat ",&rest)||starts_with(s,"تکرار ",&rest)) {
            int cnt = (int)eval_num(rest); if (cnt < 0) cnt = 0; if (cnt > RAK_MAX_LOOP) cnt = RAK_MAX_LOOP;
            int be = find_end(lines,i+1,end+1);
            for (int r = 1; r <= cnt; r++) {
                set_var_num("i",(double)r); set_var_num("شمارنده",(double)r);
                exec_block(lines,i+1,be-1);
            }
            i = be;
        } else if (starts_with(s,"while ",&rest)||starts_with(s,"تا_وقتی ",&rest)) {
            int be = find_end(lines,i+1,end+1);
            int guard = 0;
            while (eval_cond(rest) && guard++ < RAK_MAX_LOOP) exec_block(lines,i+1,be-1);
            if (guard >= RAK_MAX_LOOP) { fprintf(stderr,"[RAK Error] Loop safety limit reached\n"); rak_had_error=1; }
            i = be;
        } else if (starts_with(s,"train_linear ",&rest)||starts_with(s,"آموزش_خطی ",&rest)) {
            char *ar = strstr(rest,"->");
            if (ar) {
                *ar = '\0'; double xs[64], ys[64]; int nx=0, ny=0;
                for (char *t=strtok(rest,", "); t&&nx<64; t=strtok(NULL,", ")) xs[nx++]=atof(t);
                for (char *t=strtok(ar+2,", "); t&&ny<64; t=strtok(NULL,", ")) ys[ny++]=atof(t);
                ai_train_linear(xs, ys, nx<ny?nx:ny, 2000, 0.01, &model_w, &model_b);
                set_var_num("model_w",model_w); set_var_num("model_b",model_b);
                set_var_num("وزن_مدل",model_w); set_var_num("بایاس_مدل",model_b);
            }
        } else if (starts_with(s,"db_set ",&rest)||starts_with(s,"ذخیره_داده ",&rest)) {
            char k[128], v[512], rv[512];
            if (extract_two_quoted(rest,k,sizeof(k),v,sizeof(v))) { render_template(v,rv,sizeof(rv)); db_set(k,rv); }
        } else if (starts_with(s,"db_get ",&rest)||starts_with(s,"خواندن_داده ",&rest)) {
            char k[128], vn[64], val[512];
            if (extract_two_quoted(rest,k,sizeof(k),vn,sizeof(vn))) { db_get(k,val,sizeof(val)); set_var_str(vn,val); }
        } else if (starts_with(s,"push ",&rest)||starts_with(s,"افزودن_لیست ",&rest)) {
            char ln[64], it[256], rit[256];
            if (extract_two_quoted(rest,ln,sizeof(ln),it,sizeof(it))) { render_template(it,rit,sizeof(rit)); list_push(ln,rit); }
        } else if (starts_with(s,"let ",&rest)||starts_with(s,"متغیر ",&rest)) {
            char *eq = strchr(rest,'='); if (!eq) continue; *eq = '\0';
            char *nm = trim(rest), *vl = trim(eq+1);
            if (vl[0]=='"') { char st[MAX_STR], rd[MAX_STR]; if (extract_arg(vl,st,MAX_STR)) { render_template(st,rd,MAX_STR); set_var_str(nm,rd); } }
            else set_var_num(nm, eval_num(vl));
        } else if (starts_with(s,"input ",&rest)||starts_with(s,"ورودی ",&rest)) {
            char prompt[256], name[64], line[1024];
            if (extract_two_quoted(rest,prompt,sizeof(prompt),name,sizeof(name))) {
                printf("%s",prompt); fflush(stdout);
                if (fgets(line,sizeof(line),stdin)) { line[strcspn(line,"\r\n")]=0; set_var_str(name,line); }
            }
        } else if (starts_with(s,"sleep ",&rest)||starts_with(s,"مکث ",&rest)) {
            double sec=eval_num(rest); if(sec>0 && sec<86400) { struct timespec ts={(time_t)sec,(long)((sec-floor(sec))*1e9)}; nanosleep(&ts,NULL); }
        } else if (starts_with(s,"print ",&rest)||starts_with(s,"چاپ ",&rest)) {
            rest = trim(rest);
            if (rest[0]=='"') { char st[MAX_STR], rd[MAX_STR]; if (extract_arg(rest,st,MAX_STR)) { render_template(st,rd,MAX_STR); printf("%s\n",rd); } }
            else { Variable *v = find_var(rest); if (v) { if (v->type==VAL_STR) printf("%s\n",v->str_val); else printf("%.4f\n",v->num_val); } else printf("%.4f\n",eval_num(rest)); }
        } else if (starts_with(s,"api ",&rest)||starts_with(s,"ایپیآی ",&rest)) {
            char p[128], b[MAX_STR];
            if (extract_two_quoted(rest,p,sizeof(p),b,sizeof(b))) web_add_route(p,b,"application/json; charset=UTF-8",0);
        } else if (starts_with(s,"serve ",&rest)||starts_with(s,"اجرا ",&rest)) {
            int pt = (int)eval_num(trim(rest)); if (pt>0) web_serve(pt);
        } else if (strcmp(s,"cgi")==0||strcmp(s,"هاست")==0) {
            web_serve_cgi();
        }
    }
}

int run_script_file(const char *fn) {
    FILE *fp = fopen(fn, "r");
    if (!fp) { printf("[Rak Error] Cannot open: %s\n", fn); return 0; }
    char (*lines)[MAX_LINE_LEN] = malloc(sizeof(char[MAX_LINES][MAX_LINE_LEN]));
    if (!lines) { fclose(fp); return 0; }
    int c = 0;
    while (c < MAX_LINES && fgets(lines[c], MAX_LINE_LEN, fp)) c++;
    fclose(fp);
    if (c > 0) exec_block(lines, 0, c - 1);
    free(lines);
    return 1;
}

int main(int argc, char *argv[]) {
    if (argc < 2 || strcmp(argv[1],"--help")==0 || strcmp(argv[1],"-h")==0) {
        printf("Rak Programming Language v4.1 PRO\nUsage: rak <file.rak> [--check]\nOptions: --version, --help, --check\n");
        return argc < 2 ? 1 : 0;
    }
    if (strcmp(argv[1],"--version")==0||strcmp(argv[1],"-v")==0) {
        printf("Rak 4.1.0 PRO Native C Core\n"); return 0;
    }
    if (argc > 2 && strcmp(argv[2],"--check")==0) {
        FILE *fp=fopen(argv[1],"r"); if(!fp){fprintf(stderr,"[RAK Error] Cannot open: %s\n",argv[1]);return 1;}
        char line[MAX_LINE_LEN]; int n=0; while(fgets(line,sizeof(line),fp)) n++; fclose(fp);
        printf("RAK check: file readable (%d lines). Full syntax validation is not yet implemented.\n",n); return 0;
    }
    int ok=run_script_file(argv[1]);
    return (ok && !rak_had_error) ? 0 : 1;
}
