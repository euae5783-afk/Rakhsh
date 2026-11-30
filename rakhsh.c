#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <unistd.h>
#include <arpa/inet.h>

#define MAX_VARS 512
#define MAX_ROUTES 128
#define MAX_STR 16384
#define MAX_LINES 2048
#define MAX_LINE_LEN 2048

typedef enum { VAL_NUM, VAL_STR } ValueType;
typedef struct { char name[64]; ValueType type; double num_val; char str_val[MAX_STR]; } Variable;
typedef struct { char path[128]; char body[MAX_STR]; char content_type[64]; int is_native_page; } Route;

static Variable vars[MAX_VARS];
static int var_count = 0;
static Route routes[MAX_ROUTES];
static int route_count = 0;
static int dark_theme = 1;
static double model_w = 0.0, model_b = 0.0;

int run_script_file(const char *filename);

static int starts_with(const char *str, const char *prefix, char **after) {
    size_t len = strlen(prefix);
    if (strncmp(str, prefix, len) == 0) { if (after) *after = (char *)(str + len); return 1; }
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
    for (int i = 0; i < var_count; i++) if (strcmp(vars[i].name, name) == 0) return &vars[i];
    return NULL;
}

static void set_var_num(const char *name, double val) {
    Variable *v = find_var(name);
    if (!v && var_count < MAX_VARS) { v = &vars[var_count++]; snprintf(v->name, sizeof(v->name), "%s", name); }
    if (v) { v->type = VAL_NUM; v->num_val = val; }
}

static void set_var_str(const char *name, const char *val) {
    Variable *v = find_var(name);
    if (!v && var_count < MAX_VARS) { v = &vars[var_count++]; snprintf(v->name, sizeof(v->name), "%s", name); }
    if (v) { v->type = VAL_STR; snprintf(v->str_val, sizeof(v->str_val), "%s", val); }
}

static void render_template(const char *tpl, char *out, size_t out_size) {
    size_t oi = 0; const char *p = tpl;
    while (*p && oi < out_size - 1) {
        if (p[0] == '{' && p[1] == '{') {
            const char *end = strstr(p + 2, "}}");
            if (end) {
                char vname[64]; size_t len = (size_t)(end - (p + 2));
                if (len >= sizeof(vname)) len = sizeof(vname) - 1;
                memcpy(vname, p + 2, len); vname[len] = '\0';
                Variable *v = find_var(trim(vname));
                char val_buf[MAX_STR];
                if (v) {
                    if (v->type == VAL_STR) snprintf(val_buf, sizeof(val_buf), "%s", v->str_val);
                    else snprintf(val_buf, sizeof(val_buf), "%.4f", v->num_val);
                } else val_buf[0] = '\0';
                size_t vlen = strlen(val_buf);
                if (oi + vlen >= out_size - 1) vlen = out_size - 1 - oi;
                memcpy(out + oi, val_buf, vlen); oi += vlen; p = end + 2; continue;
            }
        }
        out[oi++] = *p++;
    }
    out[oi] = '\0';
}

static double ai_relu(double x) { return x > 0.0 ? x : 0.0; }
static double ai_sigmoid(double x) { return 1.0 / (1.0 + exp(-x)); }
static double ai_neuron(double x1, double x2, double w1, double w2, double b) { return ai_relu(x1*w1 + x2*w2 + b); }
static double ai_dot(double a1, double a2, double b1, double b2) { return a1*b1 + a2*b2; }
static void ai_train_linear(const double *xs, const double *ys, int n, int epochs, double lr, double *ow, double *ob) {
    double w = 0.0, b = 0.0;
    for (int ep = 0; ep < epochs && n > 0; ep++) {
        double dw = 0.0, db = 0.0;
        for (int i = 0; i < n; i++) { double err = (w*xs[i] + b) - ys[i]; dw += (2.0/n)*err*xs[i]; db += (2.0/n)*err; }
        w -= lr * dw; b -= lr * db;
    }
    *ow = w; *ob = b;
}

static void web_add_route(const char *path, const char *body, const char *ctype, int is_native) {
    for (int i = 0; i < route_count; i++) {
        if (strcmp(routes[i].path, path) == 0) {
            snprintf(routes[i].body, sizeof(routes[i].body), "%s", body);
            snprintf(routes[i].content_type, sizeof(routes[i].content_type), "%s", ctype);
            routes[i].is_native_page = is_native; return;
        }
    }
    if (route_count >= MAX_ROUTES) return;
    snprintf(routes[route_count].path, sizeof(routes[route_count].path), "%s", path);
    snprintf(routes[route_count].body, sizeof(routes[route_count].body), "%s", body);
    snprintf(routes[route_count].content_type, sizeof(routes[route_count].content_type), "%s", ctype);
    routes[route_count].is_native_page = is_native; route_count++;
}

static void wrap_native_page(const char *inner, char *out, size_t sz) {
    const char *bg = dark_theme ? "#0b1120" : "#f8fafc", *fg = dark_theme ? "#e2e8f0" : "#0f172a";
    const char *cbg = dark_theme ? "#1e293b" : "#ffffff", *brd = dark_theme ? "#334155" : "#cbd5e1";
    const char *acc = dark_theme ? "#38bdf8" : "#0284c7", *codebg = dark_theme ? "#020617" : "#f1f5f9";
    snprintf(out, sz,
        "<!DOCTYPE html><html lang='fa' dir='rtl'><head><meta charset='UTF-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1.0'><title>Rakhsh Web</title>"
        "<style>*{box-sizing:border-box}body{margin:0;font-family:system-ui,Tahoma,sans-serif;background:%s;color:%s;line-height:1.8;padding:28px 16px}"
        ".rk-wrap{max-width:860px;margin:0 auto}.rk-h1{color:%s;font-size:2rem;margin:0 0 12px}.rk-sub{opacity:.85;margin:0 0 20px}"
        ".rk-card{background:%s;border:1px solid %s;border-radius:14px;padding:18px;margin:14px 0}.rk-card h3{margin:0 0 8px;color:%s}"
        ".rk-btn{display:inline-block;background:%s;color:#0f172a;padding:10px 20px;border-radius:10px;text-decoration:none;font-weight:bold;margin:8px 6px 8px 0}"
        ".rk-code{background:%s;border:1px solid %s;border-radius:10px;padding:14px;font-family:monospace;overflow-x:auto;margin:12px 0;color:%s}"
        ".rk-hr{border:none;border-top:1px solid %s;margin:22px 0}.rk-foot{margin-top:32px;font-size:.85rem;opacity:.65;text-align:center}"
        "</style></head><body><div class='rk-wrap'>%s<div class='rk-foot'>Powered by Rakhsh (.rak) Native Core v2.1</div></div></body></html>",
        bg, fg, acc, cbg, brd, acc, acc, codebg, brd, acc, brd, inner);
}

static void web_serve(int port) {
    int sfd = socket(AF_INET, SOCK_STREAM, 0), opt = 1;
    setsockopt(sfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET; addr.sin_addr.s_addr = INADDR_ANY; addr.sin_port = htons(port);
    if (bind(sfd, (struct sockaddr *)&addr, sizeof(addr)) < 0) { perror("Bind error"); return; }
    listen(sfd, 32);
    printf("\n[RakhshWeb] Server Running! Open Chrome: http://localhost:%d\n", port); fflush(stdout);
    while (1) {
        int cfd = accept(sfd, NULL, NULL);
        if (cfd < 0) continue;
        char req[4096] = {0}, method[16] = {0}, path[256] = {0};
        if (read(cfd, req, sizeof(req) - 1) > 0) sscanf(req, "%15s %255s", method, path);
        char *q = strchr(path, '?'); if (q) *q = '\0';
        static char rendered[MAX_STR * 2], resp[MAX_STR * 2 + 2048];
        const char *ctype = "text/html; charset=UTF-8", *status = "404 Not Found";
        snprintf(resp, sizeof(resp), "<h1 style='text-align:center'>404 - صفحه پیدا نشد</h1>");
        for (int i = 0; i < route_count; i++) {
            if (strcmp(routes[i].path, path) == 0) {
                status = "200 OK"; ctype = routes[i].content_type;
                render_template(routes[i].body, rendered, sizeof(rendered));
                if (routes[i].is_native_page) wrap_native_page(rendered, resp, sizeof(resp));
                else snprintf(resp, sizeof(resp), "%s", rendered);
                break;
            }
        }
        char hdr[512];
        int hlen = snprintf(hdr, sizeof(hdr), "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", status, ctype, strlen(resp));
        ssize_t w1 = write(cfd, hdr, hlen); ssize_t w2 = write(cfd, resp, strlen(resp));
        (void)w1; (void)w2; close(cfd);
    }
}

static int extract_quoted(const char *src, char *out, int max_len) {
    const char *s = strchr(src, '"'); if (!s) return 0; s++;
    const char *e = strrchr(s, '"'); if (!e) return 0;
    int len = (int)(e - s); if (len >= max_len) len = max_len - 1;
    memcpy(out, s, len); out[len] = '\0'; return 1;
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
    size_t cur = strlen(dst); if (cur < sz - 1) snprintf(dst + cur, sz - cur, "%s", src);
}

static double eval_num(const char *expr) {
    char buf[256]; snprintf(buf, sizeof(buf), "%s", expr); char *e = trim(buf);
    double a, b, c, d, bias;
    if (sscanf(e, "neuron(%lf,%lf,%lf,%lf,%lf)", &a,&b,&c,&d,&bias)==5 || sscanf(e, "نورون(%lf,%lf,%lf,%lf,%lf)", &a,&b,&c,&d,&bias)==5) return ai_neuron(a,b,c,d,bias);
    if (sscanf(e, "sigmoid(%lf)", &a)==1 || sscanf(e, "سیگموئید(%lf)", &a)==1) return ai_sigmoid(a);
    if (sscanf(e, "relu(%lf)", &a)==1 || sscanf(e, "رلو(%lf)", &a)==1) return ai_relu(a);
    if (sscanf(e, "dot(%lf,%lf,%lf,%lf)", &a,&b,&c,&d)==4 || sscanf(e, "ضرب_داخلی(%lf,%lf,%lf,%lf)", &a,&b,&c,&d)==4) return ai_dot(a,b,c,d);
    if (sscanf(e, "predict(%lf)", &a)==1 || sscanf(e, "پیشبینی(%lf)", &a)==1) return model_w*a + model_b;
    Variable *v = find_var(e); if (v && v->type == VAL_NUM) return v->num_val;
    return atof(e);
}

static int is_end(const char *s) { return strcmp(s, "end") == 0 || strcmp(s, "پایان") == 0; }

static int find_end(char (*lines)[MAX_LINE_LEN], int start, int total) {
    int depth = 1;
    for (int i = start; i < total; i++) {
        char tmp[MAX_LINE_LEN]; snprintf(tmp, sizeof(tmp), "%s", lines[i]); char *s = trim(tmp);
        if (starts_with(s,"if ",NULL)||starts_with(s,"اگر ",NULL)||starts_with(s,"repeat ",NULL)||starts_with(s,"تکرار ",NULL)||starts_with(s,"page ",NULL)||starts_with(s,"صفحه ",NULL)) depth++;
        else if (is_end(s) && --depth == 0) return i;
    }
    return total - 1;
}

static void build_page(char (*lines)[MAX_LINE_LEN], int start, int end, const char *route_path) {
    static char pb[MAX_STR]; pb[0] = '\0';
    for (int i = start; i <= end; i++) {
        char buf[MAX_LINE_LEN], p1[1024], p2[1024], el[2560], *rest = NULL;
        snprintf(buf, sizeof(buf), "%s", lines[i]); char *s = trim(buf);
        if (starts_with(s,"title ",&rest)||starts_with(s,"عنوان ",&rest)) { if (extract_quoted(rest,p1,sizeof(p1))) { snprintf(el,sizeof(el),"<h1 class='rk-h1'>%s</h1>",p1); append_str(pb,sizeof(pb),el); } }
        else if (starts_with(s,"subtitle ",&rest)||starts_with(s,"زیرعنوان ",&rest)) { if (extract_quoted(rest,p1,sizeof(p1))) { snprintf(el,sizeof(el),"<p class='rk-sub'>%s</p>",p1); append_str(pb,sizeof(pb),el); } }
        else if (starts_with(s,"text ",&rest)||starts_with(s,"متن ",&rest)) { if (extract_quoted(rest,p1,sizeof(p1))) { snprintf(el,sizeof(el),"<p>%s</p>",p1); append_str(pb,sizeof(pb),el); } }
        else if (starts_with(s,"card ",&rest)||starts_with(s,"کارت ",&rest)) { if (extract_two_quoted(rest,p1,sizeof(p1),p2,sizeof(p2))) { snprintf(el,sizeof(el),"<div class='rk-card'><h3>%s</h3><p>%s</p></div>",p1,p2); append_str(pb,sizeof(pb),el); } }
        else if (starts_with(s,"button ",&rest)||starts_with(s,"دکمه ",&rest)) { if (extract_two_quoted(rest,p1,sizeof(p1),p2,sizeof(p2))) { snprintf(el,sizeof(el),"<a class='rk-btn' href='%s'>%s</a>",p2,p1); append_str(pb,sizeof(pb),el); } }
        else if (starts_with(s,"code ",&rest)||starts_with(s,"کد ",&rest)) { if (extract_quoted(rest,p1,sizeof(p1))) { snprintf(el,sizeof(el),"<div class='rk-code'>%s</div>",p1); append_str(pb,sizeof(pb),el); } }
        else if (strcmp(s,"divider")==0||strcmp(s,"خط")==0) append_str(pb,sizeof(pb),"<hr class='rk-hr'>");
    }
    web_add_route(route_path, pb, "text/html; charset=UTF-8", 1);
}

static void exec_block(char (*lines)[MAX_LINE_LEN], int start, int end) {
    for (int i = start; i <= end; i++) {
        char buf[MAX_LINE_LEN], *rest = NULL; snprintf(buf, sizeof(buf), "%s", lines[i]); char *s = trim(buf);
        if (!*s || s[0]=='#' || (s[0]=='/' && s[1]=='/') || is_end(s)) continue;
        if (starts_with(s,"import ",&rest)||starts_with(s,"افزودن ",&rest)) { char lp[256]; if (extract_quoted(rest,lp,sizeof(lp))) run_script_file(lp); }
        else if (starts_with(s,"theme ",&rest)||starts_with(s,"تم ",&rest)) { char tn[64]; if (extract_quoted(rest,tn,sizeof(tn))) dark_theme = !(strcmp(tn,"light")==0||strcmp(tn,"روشن")==0); }
        else if (starts_with(s,"page ",&rest)||starts_with(s,"صفحه ",&rest)) { char rp[128]; int be = find_end(lines,i+1,end+1); if (extract_quoted(rest,rp,sizeof(rp))) build_page(lines,i+1,be-1,rp); i = be; }
        else if (starts_with(s,"train_linear ",&rest)||starts_with(s,"آموزش_خطی ",&rest)) {
            char *ar = strstr(rest,"->"); if (ar) {
                *ar = '\0'; double xs[64], ys[64]; int nx=0, ny=0;
                for (char *t=strtok(rest,", "); t&&nx<64; t=strtok(NULL,", ")) xs[nx++]=atof(t);
                for (char *t=strtok(ar+2,", "); t&&ny<64; t=strtok(NULL,", ")) ys[ny++]=atof(t);
                ai_train_linear(xs, ys, nx<ny?nx:ny, 2000, 0.01, &model_w, &model_b);
                set_var_num("model_w",model_w); set_var_num("model_b",model_b); set_var_num("وزن_مدل",model_w); set_var_num("بایاس_مدل",model_b);
            }
        }
        else if (starts_with(s,"let ",&rest)||starts_with(s,"متغیر ",&rest)) {
            char *eq = strchr(rest,'='); if (!eq) continue; *eq = '\0'; char *nm = trim(rest), *vl = trim(eq+1);
            if (vl[0]=='"') { char st[MAX_STR], rd[MAX_STR]; if (extract_quoted(vl,st,MAX_STR)) { render_template(st,rd,MAX_STR); set_var_str(nm,rd); } }
            else set_var_num(nm, eval_num(vl));
        }
        else if (starts_with(s,"print ",&rest)||starts_with(s,"چاپ ",&rest)) {
            rest = trim(rest);
            if (rest[0]=='"') { char st[MAX_STR], rd[MAX_STR]; if (extract_quoted(rest,st,MAX_STR)) { render_template(st,rd,MAX_STR); printf("%s\n",rd); } }
            else { Variable *v = find_var(rest); if (v) { if (v->type==VAL_STR) printf("%s\n",v->str_val); else printf("%.4f\n",v->num_val); } else printf("%.4f\n",eval_num(rest)); }
        }
        else if (starts_with(s,"api ",&rest)||starts_with(s,"ایپیآی ",&rest)) { char p[128], b[MAX_STR]; if (extract_two_quoted(rest,p,sizeof(p),b,sizeof(b))) web_add_route(p,b,"application/json; charset=UTF-8",0); }
        else if (starts_with(s,"serve ",&rest)||starts_with(s,"اجرا ",&rest)) { int pt = (int)eval_num(trim(rest)); if (pt>0) web_serve(pt); }
    }
}

int run_script_file(const char *fn) {
    FILE *fp = fopen(fn, "r"); if (!fp) { printf("[Rakhsh Error] Cannot open: %s\n", fn); return 0; }
    char (*lines)[MAX_LINE_LEN] = malloc(sizeof(char[MAX_LINES][MAX_LINE_LEN])); int c = 0;
    while (c < MAX_LINES && fgets(lines[c], MAX_LINE_LEN, fp)) c++;
    fclose(fp);
    if (c > 0) exec_block(lines, 0, c - 1);
    free(lines);
    return 1;
}

int main(int argc, char *argv[]) {
    if (argc < 2) { printf("Rakhsh (rak) v2.1\nUsage: rak <file.rak>\n"); return 1; }
    if (strcmp(argv[1],"--version")==0||strcmp(argv[1],"-v")==0) { printf("Rakhsh (rak) 2.1.0\n"); return 0; }
    return run_script_file(argv[1]) ? 0 : 1;
}
