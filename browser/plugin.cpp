#define PACKAGE_VERSION "0.2.1"
#include <thread>
#include <chrono>
#include "common.hpp"
#include <curl/curl.h>
#include <json-c/json.h>
using Json=shared_ptr<json_object>;
static Json object(){return Json(json_object_new_object(),json_object_put);}
static size_t collect(char* data,size_t size,size_t n,void* ctx){
    auto& s=*static_cast<string*>(ctx);
    constexpr size_t limit=1048576;
    if(s.size()>limit || (size && n>(limit-s.size())/size)) return 0;
    try {s.append(data,size*n); return size*n;} catch(...){return 0;}
}
// Preserve the JSON string's actual length. A C-string conversion alone silently
// replaces an embedded NUL and everything following it with the empty suffix.
static string jsonText(json_object* value,const char* error){
    check(json_object_is_type(value,json_type_string),error);
    return string(json_object_get_string(value),size_t(json_object_get_string_len(value)));
}
static Json request(string url,string method,Json body={},long timeout=20000,const char* expectedAbsent=nullptr){
    shared_ptr<CURL> c(curl_easy_init(),curl_easy_cleanup);
    check(bool(c),"HTTP初期化失敗");
    auto h=c.get();
    string response;
    shared_ptr<curl_slist> headers(curl_slist_append(nullptr,"Content-Type: application/json"),curl_slist_free_all);
    curl_easy_setopt(h,CURLOPT_URL,url.c_str());
    curl_easy_setopt(h,CURLOPT_PROXY,"");
    curl_easy_setopt(h,CURLOPT_TIMEOUT_MS,timeout);
    curl_easy_setopt(h,CURLOPT_HTTPHEADER,headers.get());
    curl_easy_setopt(h,CURLOPT_CUSTOMREQUEST,method.c_str());
    curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,collect);
    curl_easy_setopt(h,CURLOPT_WRITEDATA,&response);
    if(body) curl_easy_setopt(h,CURLOPT_POSTFIELDS,json_object_to_json_string(body.get()));
    check(curl_easy_perform(h)==CURLE_OK,"WebDriverに接続できません");
    long status=0;
    curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status);

    Json root(json_tokener_parse(response.c_str()),json_object_put);
    json_object* v=nullptr;
    check(root && json_object_object_get_ex(root.get(),"value",&v),"WebDriverの応答が不正です");
    if(status<200 || status>=300){
        auto type=v?json_object_object_get(v,"error"):nullptr;
        string reason=json_object_is_type(type,json_type_string)?json_object_get_string(type):"";
        if(expectedAbsent && status==404 && reason==expectedAbsent) return {};
        throw runtime_error("WebDriver HTTP "+to_string(status)+" "+reason);
    }
    return Json(root,v);
}
static Handles<string> sessions;
static Value start(int,Args a){
    string url="http://127.0.0.1:"+to_string(integer(a[0],1,65535))+"/session";
    auto body=object();
    json_object_object_add(body.get(),"capabilities",json_object_new_object());
    auto v=request(url,"POST",body);
    check(bool(v),"セッション応答なし");
    auto id=json_object_object_get(v.get(),"sessionId");
    check(json_object_is_type(id,json_type_string),"セッションIDなし");
    string key=jsonText(id,"IDを取得できません");
    check(!key.empty() && key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")==string::npos,"セッションID不正");
    return sessions.add(url+"/"+key);
}
static Value go(int,Args a){
    string url=str(a[1]);
    check(url.rfind("https://",0)==0 || url.rfind("http://",0)==0,"HTTPまたはHTTPSに限定しています");
    auto body=object();
    json_object_object_add(body.get(),"url",json_object_new_string(url.c_str()));
    request(sessions.get(a[0])+"/url","POST",body);
    return hajimu_bool(true);
}
static Value title(int,Args a){
    auto v=request(sessions.get(a[0])+"/title","GET");
    check(json_object_is_type(v.get(),json_type_string),"タイトル取得失敗");
    return textValue(jsonText(v.get(),"文字列を取得できません"));
}
static string element(Args a,long waitMs=0){
    auto body=object();
    string selector=str(a[1]),base=sessions.get(a[0])+"/element";
    json_object_object_add(body.get(),"using",json_object_new_string("css selector"));
    json_object_object_add(body.get(),"value",json_object_new_string(selector.c_str()));
    Json result;
    if(!waitMs) result=request(base,"POST",body);
    else {
        using namespace chrono;
        auto deadline=steady_clock::now()+milliseconds(waitMs);
        for(;;){
            auto remaining=duration_cast<milliseconds>(deadline-steady_clock::now()).count();
            check(remaining>0,"要素待機がタイムアウトしました");
            result=request(base,"POST",body,long(remaining),"no such element");
            if(result) break;
            this_thread::sleep_until(min(deadline,steady_clock::now()+milliseconds(80)));
        }
    }
    check(bool(result),"対象なし");
    auto id=json_object_object_get(result.get(),"element-6066-11e4-a52e-4f735466cecf");
    check(json_object_is_type(id,json_type_string),"要素IDなし");
    string key=jsonText(id,"IDを取得できません");
    check(!key.empty() && key!="." && key!=".." && key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")==string::npos,"要素ID不正");
    return base+"/"+key;
}
static Value clickElement(int,Args a){
    request(element(a)+"/click","POST",object());
    return hajimu_bool(true);
}
static Value inputText(int,Args a){
    auto body=object();
    json_object_object_add(body.get(),"text",json_object_new_string(str(a[2]).c_str()));
    request(element(a)+"/value","POST",body);
    return hajimu_bool(true);
}
static Value getText(int,Args a){
    auto result=request(element(a)+"/text","GET");
    check(json_object_is_type(result.get(),json_type_string),"テキスト取得失敗");
    return textValue(jsonText(result.get(),"文字列を取得できません"));
}
static Value waitFor(int,Args a){
    element(a,integer(a[2],10,30000));
    return hajimu_bool(true);
}
static Value clearElement(int,Args a){
    request(element(a)+"/clear","POST",object());
    return hajimu_bool(true);
}
static Value currentUrl(int,Args a){
    auto v=request(sessions.get(a[0])+"/url","GET");
    check(json_object_is_type(v.get(),json_type_string),"URL取得失敗");
    return textValue(jsonText(v.get(),"文字列を取得できません"));
}
static Value stop(int,Args a){
    // Drivers may already have closed the session (window closed or timed out).
    request(sessions.get(a[0]),"DELETE",{},20000,"invalid session id");
    return sessions.close(a[0]);
}
PLUGIN("hajimu_browser",API("要素待機","wait_for",waitFor,3),API("クリア","clear",clearElement,2),API("現在URL","current_url",currentUrl,1),API("クリック","click",clickElement,2),API("入力","type_text",inputText,3),API("本文","text",getText,2),API("開始","start",start,1),API("移動","navigate",go,2),API("題名","title",title,1),API("終了","quit",stop,1))
