// SPDX-License-Identifier: MIT
#include "web_ui.h"
#include "app_ctrl.h"
#include "battery.h"
#include "ble_keyboard.h"
#include "board_config.h"
#include "eh_agent.h"
#include "store.h"

#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_http_server.h"
#include "lwip/sockets.h"
#include "esp_log.h"

static const char *TAG = "web_ui";
static httpd_handle_t s_httpd = NULL;

static const char k_index_html[] =
"<!doctype html><html lang='zh-CN'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>Fingertype XIAO</title>"
"<style>"
"body{font-family:-apple-system,BlinkMacSystemFont,sans-serif;max-width:760px;margin:20px auto;padding:0 14px;background:#f7f7f8;color:#111}"
"h1{font-size:20px;margin:0 0 12px}h2{font-size:15px;margin:0 0 8px}"
".card{background:#fff;border:1px solid #e5e7eb;border-radius:10px;padding:14px;margin-bottom:12px}"
".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(145px,1fr));gap:8px}"
".kv{background:#f9fafb;border-radius:8px;padding:8px 10px}.k{font-size:11px;color:#666}.v{font-size:14px;font-weight:600;margin-top:2px}"
"input,select,button{font-size:13px;padding:6px 10px;border-radius:6px;border:1px solid #d1d5db}"
"button{background:#111;color:#fff;border-color:#111;cursor:pointer}button.sec{background:#fff;color:#111}button.warn{background:#b91c1c;border-color:#b91c1c}"
".row{display:flex;gap:8px;flex-wrap:wrap;align-items:center;margin-top:8px}"
"table{width:100%;border-collapse:collapse;font-size:13px}td,th{text-align:left;padding:6px;border-bottom:1px solid #eee}"
".msg{font-size:13px;color:#0f766e;margin-top:6px;min-height:18px}"
"</style></head><body>"
"<h1>Fingertype XIAO · EspHub</h1>"
"<div class='card'><div class='grid' id='stats'></div>"
"<div class='row'>"
"<button class='sec' onclick='api(\"/api/ble/wake\")'>唤醒测试</button>"
"<button class='sec' onclick='api(\"/api/ble/lock\")'>锁屏 (⌃⌘Q)</button>"
"<button class='sec' onclick='toggleAwake()' id='btnAwake'>保持唤醒</button>"
"<button class='sec' onclick='api(\"/api/ble/clear_bonds\")'>清除蓝牙配对</button>"
"<button class='sec' onclick='api(\"/api/sleep\")'>立即深睡</button>"
"<button class='warn' onclick='if(confirm(\"进入 EspHub Bootloader 准备 OTA?\"))api(\"/api/bootloader\")'>进入 OTA</button>"
"</div><div class='msg' id='msg'></div></div>"

"<div class='card'><h2>1. 账户密码（仅写入，AES-256-GCM 加密，永不回传）</h2>"
"<div class='row'>"
"<select id='accIdx'><option value='0'>账户 0</option><option value='1'>账户 1</option><option value='2'>账户 2</option><option value='3'>账户 3</option></select>"
"<input id='accName' placeholder='名称 (如 Mac)'>"
"<input id='accPwd' type='password' placeholder='登录密码 (留空则不改密码)'>"
"<label><input type='checkbox' id='accEnter' checked> 自动回车</label>"
"<button onclick='saveAcc()'>保存账户</button>"
"<button class='sec' onclick='delAcc()'>删除</button>"
"</div><div id='accList' style='margin-top:8px;font-size:13px;color:#444'></div></div>"

"<div class='card'><h2>2. 指纹录入与绑定</h2>"
"<div class='row'>"
"<input id='fpName' placeholder='手指名 (如 右手食指)'>"
"<select id='fpAction'><option value='0'>输入账户 0</option><option value='1'>输入账户 1</option><option value='2'>输入账户 2</option><option value='3'>输入账户 3</option><option value='-2'>快捷键: ⌃⌘Q 锁屏</option><option value='-1'>仅验证 (不打字)</option></select>"
"<button onclick='startEnroll()'>开始录入 (按 4 次)</button>"
"<button class='sec' onclick='api(\"/api/fp/cancel\")'>取消录入</button>"
"</div><div class='msg' id='enrollMsg'></div>"
"<table style='margin-top:8px'><thead><tr><th>ID</th><th>名称</th><th>动作</th><th>操作</th></tr></thead><tbody id='fpRows'></tbody></table></div>"

"<div class='card'><h2>3. 低功耗与按键时序</h2>"
"<div class='row'>"
"<label>闲置深睡（15–86400 秒，0 禁用） <input id='sIdle' type='number' style='width:80px'></label>"
"<label>唤醒延迟(ms) <input id='sWake' type='number' style='width:75px'></label>"
"<label>按键间隔(ms) <input id='sKey' type='number' style='width:65px'></label>"
"<label>触摸唤醒Wi-Fi <select id='sWifi'><option value='0'>按需省电 (仅BLE)</option><option value='1'>每次都连 EspHub</option></select></label>"
"<label><input type='checkbox' id='sUsb'> 插 USB 禁深睡</label>"
"<label><input type='checkbox' id='sClr'> 输入前 Cmd+A 清空</label>"
"<button onclick='saveSettings()'>保存设置</button>"
"</div></div>"

"<script>"
"let st=null,loadedCfg=false;"
"async function api(url,body){const r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/json'},body:body?JSON.stringify(body):'{}'});const d=await r.json().catch(()=>({ok:r.ok}));document.getElementById('msg').textContent=d.message||(d.ok?'完成':'失败: '+(d.error||r.status));refresh();return d;}"
"async function saveAcc(){await api('/api/account/set',{index:+accIdx.value,name:accName.value||'Mac',password:accPwd.value,auto_enter:accEnter.checked});accPwd.value='';}"
"async function delAcc(){if(confirm('删除该账户密码?'))await api('/api/account/delete',{index:+accIdx.value});}"
"async function startEnroll(){const act=+fpAction.value;const b={name:fpName.value||'Finger',action:act,mod:act===-2?9:0,key:act===-2?20:0};await api('/api/fp/enroll',b);}"
"async function delFp(id){if(confirm('删除指纹 #'+id+'?'))await api('/api/fp/delete',{id});}"
"async function toggleAwake(){await api('/api/power/stay_awake',{stay_awake:!(st&&st.power.stay_awake)});}"
"async function saveSettings(){await api('/api/settings',{idle_sleep_sec:+sIdle.value,wake_delay_ms:+sWake.value,key_delay_ms:+sKey.value,wifi_mode:+sWifi.value,usb_keep_awake:sUsb.checked,clear_before_type:sClr.checked});}"
"function esc(s){return String(s||'').replace(/[&<>\"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','\"':'&quot;',\"'\":'&#39;'}[c]));}"
"async function refresh(){try{const r=await fetch('/api/status');st=await r.json();"
"const b=st.battery,bl=st.ble,fp=st.fp,pw=st.power;"
"document.getElementById('stats').innerHTML=["
"['电池',b.present?(b.percent+'% ('+b.bat_mv+' mV)'):'USB 裸板 ('+b.bat_mv+' mV)'],"
"['BLE 键盘',bl.connected?(bl.encrypted?'已连接+加密':'已连接'):(bl.advertising?'广播中':'未就绪')+' · 绑定'+bl.bond_count],"
"['ZW111 模块',fp.online?('在线 · '+fp.template_count+'/'+fp.capacity+' 枚'):'未检测到'],"
"['休眠倒计时',pw.stay_awake?'保持唤醒':(pw.usb_attached&&st.settings.usb_keep_awake?'USB防睡':(pw.sleep_in_sec>=0?pw.sleep_in_sec+' s':'已禁用'))],"
"['EspHub',st.esphub.connected?'在线':'连接中'],"
"['解锁次数',String(bl.unlock_count)+' · '+esc(bl.last_result)]"
"].map(([k,v])=>'<div class=kv><div class=k>'+k+'</div><div class=v>'+v+'</div></div>').join('');"
"btnAwake.textContent=pw.stay_awake?'取消保持唤醒':'保持唤醒';"
"enrollMsg.textContent=st.enroll.active?('录入中 ('+st.enroll.step+'/4): '+st.enroll.message):(st.enroll.message||'');"
"accList.textContent='已配置账户: '+(st.accounts.length?st.accounts.map(a=>'#'+a.index+' '+a.name+(a.auto_enter?' [⏎]':'')).join(' · '):'无');"
"fpRows.innerHTML=st.fingers.map(f=>'<tr><td>#'+f.id+'</td><td>'+esc(f.name)+'</td><td>'+(f.action>=0?'账户 '+f.action:(f.action===-2?'快捷键 0x'+f.mod.toString(16)+'+0x'+f.key.toString(16):'仅验证'))+'</td><td><button class=sec onclick=delFp('+f.id+')>删除</button></td></tr>').join('')||'<tr><td colspan=4 style=color:#888>暂无指纹</td></tr>';"
"if(!loadedCfg){loadedCfg=true;sIdle.value=st.settings.idle_sleep_sec;sWake.value=st.settings.wake_delay_ms;sKey.value=st.settings.key_delay_ms;sWifi.value=st.settings.wifi_mode;sUsb.checked=st.settings.usb_keep_awake;sClr.checked=st.settings.clear_before_type;}"
"}catch(e){}}"
"refresh();setInterval(refresh,2000);"
"</script></body></html>";

static esp_err_t send_json(httpd_req_t *req, int status, cJSON *obj)
{
    char *txt = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (!txt) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "oom");
        return ESP_FAIL;
    }
    if (status == 400) httpd_resp_set_status(req, "400 Bad Request");
    else if (status == 409) httpd_resp_set_status(req, "409 Conflict");
    else if (status == 500) httpd_resp_set_status(req, "500 Internal Server Error");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_sendstr(req, txt);
    free(txt);
    return err;
}

static esp_err_t send_result(httpd_req_t *req, bool ok, const char *msg)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", ok);
    cJSON_AddStringToObject(o, ok ? "message" : "error", msg ? msg : (ok ? "ok" : "failed"));
    return send_json(req, ok ? 200 : 400, o);
}

static cJSON *read_json_body(httpd_req_t *req)
{
    int len = req->content_len;
    if (len <= 0 || len > 1024) {
        return cJSON_CreateObject();
    }
    char *buf = calloc(1, (size_t)len + 1);
    if (!buf) {
        return NULL;
    }
    int got = 0;
    while (got < len) {
        int r = httpd_req_recv(req, buf + got, len - got);
        if (r <= 0) {
            memset(buf, 0, (size_t)len + 1);
            free(buf);
            return NULL;
        }
        got += r;
    }
    cJSON *root = cJSON_Parse(buf);
    memset(buf, 0, (size_t)len + 1);
    free(buf);
    return root;
}

static esp_err_t handle_index(httpd_req_t *req)
{
    app_touch_activity();
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, k_index_html, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t handle_status(httpd_req_t *req)
{
    cJSON *o = app_build_status_json();
    if (!o) {
        return send_result(req, false, "oom");
    }
    return send_json(req, 200, o);
}

static esp_err_t handle_account_set(httpd_req_t *req)
{
    app_touch_activity();
    cJSON *j = read_json_body(req);
    if (!j) return send_result(req, false, "invalid_json");
    cJSON *idx = cJSON_GetObjectItem(j, "index");
    cJSON *name = cJSON_GetObjectItem(j, "name");
    cJSON *pwd = cJSON_GetObjectItem(j, "password");
    cJSON *ent = cJSON_GetObjectItem(j, "auto_enter");
    int i = cJSON_IsNumber(idx) ? idx->valueint : -1;
    const char *n = cJSON_IsString(name) ? name->valuestring : "Mac";
    const char *p = cJSON_IsString(pwd) ? pwd->valuestring : "";
    bool auto_enter = cJSON_IsBool(ent) ? cJSON_IsTrue(ent) : true;
    esp_err_t err = store_set_account(i, n, p, auto_enter);
    cJSON_Delete(j);
    return send_result(req, err == ESP_OK, err == ESP_OK ? "账户已加密保存" : esp_err_to_name(err));
}

static esp_err_t handle_account_del(httpd_req_t *req)
{
    app_touch_activity();
    cJSON *j = read_json_body(req);
    if (!j) return send_result(req, false, "invalid_json");
    cJSON *idx = cJSON_GetObjectItem(j, "index");
    int i = cJSON_IsNumber(idx) ? idx->valueint : -1;
    cJSON_Delete(j);
    esp_err_t err = store_delete_account(i);
    return send_result(req, err == ESP_OK, err == ESP_OK ? "账户已删除" : esp_err_to_name(err));
}

static esp_err_t handle_fp_enroll(httpd_req_t *req)
{
    app_touch_activity();
    cJSON *j = read_json_body(req);
    if (!j) return send_result(req, false, "invalid_json");
    cJSON *name = cJSON_GetObjectItem(j, "name");
    cJSON *act = cJSON_GetObjectItem(j, "action");
    cJSON *mod = cJSON_GetObjectItem(j, "mod");
    cJSON *key = cJSON_GetObjectItem(j, "key");
    const char *n = cJSON_IsString(name) ? name->valuestring : "Finger";
    int8_t a = cJSON_IsNumber(act) ? (int8_t)act->valueint : 0;
    uint8_t m = cJSON_IsNumber(mod) ? (uint8_t)mod->valueint : 0;
    uint8_t k = cJSON_IsNumber(key) ? (uint8_t)key->valueint : 0;
    esp_err_t err = app_start_enroll(n, a, m, k);
    cJSON_Delete(j);
    return send_result(req, err == ESP_OK, err == ESP_OK ? "请将手指放到传感器上按 4 次" : esp_err_to_name(err));
}

static esp_err_t handle_fp_cancel(httpd_req_t *req)
{
    app_touch_activity();
    app_cancel_enroll();
    return send_result(req, true, "已取消录入");
}

static esp_err_t handle_fp_delete(httpd_req_t *req)
{
    app_touch_activity();
    cJSON *j = read_json_body(req);
    if (!j) return send_result(req, false, "invalid_json");
    cJSON *id = cJSON_GetObjectItem(j, "id");
    int fid = cJSON_IsNumber(id) ? id->valueint : -1;
    cJSON_Delete(j);
    if (fid < 0 || fid >= FTYPE_MAX_FINGERS) {
        return send_result(req, false, "invalid_id");
    }
    esp_err_t err = app_delete_finger((uint16_t)fid);
    return send_result(req, err == ESP_OK, err == ESP_OK ? "指纹已删除" : esp_err_to_name(err));
}

static esp_err_t handle_settings(httpd_req_t *req)
{
    app_touch_activity();
    cJSON *j = read_json_body(req);
    if (!j) return send_result(req, false, "invalid_json");
    ftype_settings_t cfg;
    store_get_settings(&cfg);
    cJSON *v;
    if (cJSON_IsNumber((v = cJSON_GetObjectItem(j, "idle_sleep_sec")))) cfg.idle_sleep_sec = (uint32_t)v->valueint;
    if (cJSON_IsNumber((v = cJSON_GetObjectItem(j, "wake_delay_ms"))))  cfg.wake_delay_ms = (uint16_t)v->valueint;
    if (cJSON_IsNumber((v = cJSON_GetObjectItem(j, "key_delay_ms"))))   cfg.key_delay_ms = (uint16_t)v->valueint;
    if (cJSON_IsNumber((v = cJSON_GetObjectItem(j, "wifi_mode"))))      cfg.wifi_mode = (uint8_t)v->valueint;
    if (cJSON_IsBool((v = cJSON_GetObjectItem(j, "usb_keep_awake"))))   cfg.usb_keep_awake = cJSON_IsTrue(v);
    if (cJSON_IsBool((v = cJSON_GetObjectItem(j, "clear_before_type"))))cfg.clear_before_type = cJSON_IsTrue(v);
    cJSON_Delete(j);
    esp_err_t err = store_set_settings(&cfg);
    return send_result(req, err == ESP_OK, err == ESP_OK ? "设置已保存" : esp_err_to_name(err));
}

static esp_err_t handle_stay_awake(httpd_req_t *req)
{
    app_touch_activity();
    cJSON *j = read_json_body(req);
    if (!j) return send_result(req, false, "invalid_json");
    cJSON *v = cJSON_GetObjectItem(j, "stay_awake");
    bool stay = cJSON_IsBool(v) ? cJSON_IsTrue(v) : false;
    cJSON_Delete(j);
    app_set_stay_awake(stay);
    return send_result(req, true, stay ? "已开启保持唤醒" : "已恢复自动休眠");
}

static esp_err_t handle_sleep(httpd_req_t *req)
{
    app_request_sleep_now();
    return send_result(req, true, "正在进入深睡");
}

static esp_err_t handle_ble_wake(httpd_req_t *req)
{
    app_touch_activity();
    esp_err_t err = ble_kb_send_wake();
    return send_result(req, err == ESP_OK, err == ESP_OK ? "已发送唤醒键" : esp_err_to_name(err));
}

static esp_err_t handle_ble_lock(httpd_req_t *req)
{
    app_touch_activity();
    esp_err_t err = ble_kb_send_shortcut(0x01 | 0x08, 0x14); /* Ctrl+Cmd+Q */
    return send_result(req, err == ESP_OK, err == ESP_OK ? "已发送锁屏 ⌃⌘Q" : esp_err_to_name(err));
}

static esp_err_t handle_ble_clear_bonds(httpd_req_t *req)
{
    app_touch_activity();
    esp_err_t err = ble_kb_clear_bonds();
    return send_result(req, err == ESP_OK, err == ESP_OK ? "已清除蓝牙配对" : esp_err_to_name(err));
}

static esp_err_t handle_bootloader(httpd_req_t *req)
{
    send_result(req, true, "正在重启进入 EspHub Bootloader");
    vTaskDelay(pdMS_TO_TICKS(200));
    (void)eh_enter_bootloader();
    return ESP_OK;
}

/* The EspHub agent connects to 127.0.0.1. Reject direct LAN sessions
 * before processing any HTTP requests, including enrollment and settings. */
static esp_err_t accept_tunnel_only(httpd_handle_t server, int fd)
{
    (void)server;
    struct sockaddr_storage peer = {0};
    socklen_t len = sizeof(peer);
    if (getpeername(fd, (struct sockaddr *)&peer, &len) != 0) {
        return ESP_FAIL;
    }
    if (peer.ss_family == AF_INET) {
        const struct sockaddr_in *v4 = (const struct sockaddr_in *)&peer;
        return v4->sin_addr.s_addr == htonl(INADDR_LOOPBACK) ? ESP_OK : ESP_FAIL;
    }
#if CONFIG_LWIP_IPV6
    /* Dual-stack listeners can represent the same IPv4 peer as ::ffff:127.0.0.1. */
    if (peer.ss_family == AF_INET6) {
        const struct sockaddr_in6 *v6 = (const struct sockaddr_in6 *)&peer;
        static const uint8_t mapped[16] = {
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 127, 0, 0, 1
        };
        return memcmp(v6->sin6_addr.s6_addr, mapped, sizeof(mapped)) == 0 ? ESP_OK : ESP_FAIL;
    }
#endif
    return ESP_FAIL;
}

esp_err_t web_ui_start(void)
{
    if (s_httpd) {
        return ESP_OK;
    }
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 80;
    cfg.open_fn = accept_tunnel_only;
    cfg.max_uri_handlers = 16;
    cfg.stack_size = 6144;
    esp_err_t err = httpd_start(&s_httpd, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed: %s", esp_err_to_name(err));
        return err;
    }

    static const httpd_uri_t uris[] = {
        { .uri = "/",                    .method = HTTP_GET,  .handler = handle_index },
        { .uri = "/api/status",          .method = HTTP_GET,  .handler = handle_status },
        { .uri = "/api/account/set",     .method = HTTP_POST, .handler = handle_account_set },
        { .uri = "/api/account/delete",  .method = HTTP_POST, .handler = handle_account_del },
        { .uri = "/api/fp/enroll",       .method = HTTP_POST, .handler = handle_fp_enroll },
        { .uri = "/api/fp/cancel",       .method = HTTP_POST, .handler = handle_fp_cancel },
        { .uri = "/api/fp/delete",       .method = HTTP_POST, .handler = handle_fp_delete },
        { .uri = "/api/settings",        .method = HTTP_POST, .handler = handle_settings },
        { .uri = "/api/power/stay_awake",.method = HTTP_POST, .handler = handle_stay_awake },
        { .uri = "/api/sleep",           .method = HTTP_POST, .handler = handle_sleep },
        { .uri = "/api/ble/wake",        .method = HTTP_POST, .handler = handle_ble_wake },
        { .uri = "/api/ble/lock",        .method = HTTP_POST, .handler = handle_ble_lock },
        { .uri = "/api/ble/clear_bonds", .method = HTTP_POST, .handler = handle_ble_clear_bonds },
        { .uri = "/api/bootloader",      .method = HTTP_POST, .handler = handle_bootloader },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        (void)httpd_register_uri_handler(s_httpd, &uris[i]);
    }
    ESP_LOGI(TAG, "Web UI started on port 80");
    return ESP_OK;
}

void web_ui_stop(void)
{
    if (s_httpd) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
    }
}
