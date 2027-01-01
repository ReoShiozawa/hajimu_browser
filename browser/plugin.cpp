#define PACKAGE_VERSION "0.4.0"
#include <thread>
#include <chrono>
#include "common.hpp"
#include "output.hpp"
#include <curl/curl.h>
#include <json-c/json.h>
#include <filesystem>
#include <set>
using Json=shared_ptr<json_object>;
static Json object(){return Json(json_object_new_object(),json_object_put);}
template<size_t limit>
static size_t collect(char* data,size_t size,size_t n,void* ctx){
    auto& s=*static_cast<string*>(ctx);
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
    curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,
                     url.size()>=11 && url.compare(url.size()-11,11,"/screenshot")==0
                     ?collect<16*1048576>:collect<1048576>);
    curl_easy_setopt(h,CURLOPT_WRITEDATA,&response);
    if(body) curl_easy_setopt(h,CURLOPT_POSTFIELDS,json_object_to_json_string(body.get()));
    auto rc=curl_easy_perform(h);
    check(rc!=CURLE_OPERATION_TIMEDOUT,"WebDriverがタイムアウトしました");
    check(rc!=CURLE_WRITE_ERROR,"WebDriver応答が大きすぎます");
    check(rc==CURLE_OK,"WebDriverに接続できません");
    long status=0;
    curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status);

    Json root(json_tokener_parse(response.c_str()),json_object_put);
    json_object* v=nullptr;
    check(root && json_object_object_get_ex(root.get(),"value",&v),"WebDriverの応答が不正です");
    if(status<200 || status>=300){
        auto type=v?json_object_object_get(v,"error"):nullptr;
        string reason=json_object_is_type(type,json_type_string)?jsonText(type,"エラー応答不正"):"";
        if(expectedAbsent && status==404 && reason==expectedAbsent) return {};
        throw runtime_error("WebDriver HTTP "+to_string(status)+" "+reason);
    }
    return Json(root,v);
}
static Handles<string> sessions;
static set<int> fixtureSessions;
static Value startSession(Args a,bool chrome,bool fixture=false){
    string url="http://127.0.0.1:"+to_string(integer(a[0],1,65535))+"/session";
    auto body=object();
    auto caps=json_object_new_object();
    json_object_object_add(body.get(),"capabilities",caps);
    if(chrome){
        auto match=json_object_new_object();
        json_object_object_add(caps,"alwaysMatch",match);
        json_object_object_add(match,"browserName",json_object_new_string("chrome"));
        auto opts=json_object_new_object();
        json_object_object_add(match,"goog:chromeOptions",opts);
        auto flags=json_object_new_array();
        json_object_object_add(opts,"args",flags);
        for(auto flag:{"--headless","--disable-background-networking","--no-first-run"})
            json_object_array_add(flags,json_object_new_string(flag));
        if(fixture){
            for(auto flag:{"--disable-sync","--disable-component-update","--disable-extensions",
                 "--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1, EXCLUDE localhost"})
                json_object_array_add(flags,json_object_new_string(flag));
        }
    }
    auto v=request(url,"POST",body);
    check(bool(v),"セッション応答なし");
    auto id=json_object_object_get(v.get(),"sessionId");
    check(json_object_is_type(id,json_type_string),"セッションIDなし");
    string key=jsonText(id,"IDを取得できません");
    check(!key.empty() && key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")==string::npos,"セッションID不正");
    auto idValue=sessions.add(url+"/"+key);
    if(fixture)fixtureSessions.insert(int(idValue.number));
    return idValue;
}
static Value start(int,Args a){return startSession(a,false);}
static Value headless(int,Args a){return startSession(a,true);}
static Value fixtureHeadless(int,Args a){return startSession(a,true,true);}
static bool fixtureURL(const string& url){
    constexpr const char* prefix="http://127.0.0.1:";
    const size_t begin=strlen(prefix);
    if(url.size()>8192||url.rfind(prefix,0)!=0)return false;
    size_t p=begin;
    unsigned port=0;
    while(p<url.size()&&url[p]>='0'&&url[p]<='9'){
        if(p-begin>=5)return false;
        port=port*10+unsigned(url[p++]-'0');
    }
    return p>begin&&port>=1&&port<=65535&&(p==url.size()||url[p]=='/');
}
static Value go(int,Args a){
    string url=str(a[1]);
    check(url.rfind("https://",0)==0 || url.rfind("http://",0)==0,"HTTPまたはHTTPSに限定しています");
    if(fixtureSessions.count(integer(a[0],1)))check(fixtureURL(url),"fixtureは明示ローカルURL専用です");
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
static Json locator(Args a){
    auto body=object();
    string selector=str(a[1]);
    json_object_object_add(body.get(),"using",json_object_new_string("css selector"));
    json_object_object_add(body.get(),"value",json_object_new_string(selector.c_str()));
    return body;
}
static string elementId(Args a,long waitMs=0){
    auto body=locator(a);
    string base=sessions.get(a[0])+"/element";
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
    return key;
}
static string element(Args a,long waitMs=0){
    return sessions.get(a[0])+"/element/"+elementId(a,waitMs);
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
    fixtureSessions.erase(integer(a[0],1));
    return sessions.close(a[0]);
}
static Value countElements(int,Args a){
    auto result=request(sessions.get(a[0])+"/elements","POST",locator(a));
    check(json_object_is_type(result.get(),json_type_array),"要素一覧が不正です");
    return hajimu_number(json_object_array_length(result.get()));
}
static Value attribute(int,Args a){
    string name=str(a[2]);
    check(!name.empty() && name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_:")==string::npos,"属性名不正");
    auto v=request(element(a)+"/attribute/"+name,"GET");
    return v?textValue(jsonText(v.get(),"属性値が不正です")):hajimu_null();
}
static Value inputValue(int,Args a){
    auto v=request(element(a)+"/property/value","GET");
    return textValue(jsonText(v.get(),"文字列の入力値がありません"));
}
static Value state(Args a,const char* suffix){
    auto v=request(element(a)+suffix,"GET");
    check(json_object_is_type(v.get(),json_type_boolean),"要素状態が不正です");
    return hajimu_bool(json_object_get_boolean(v.get()));
}
static Value enabled(int,Args a){return state(a,"/enabled");}
static Value selected(int,Args a){return state(a,"/selected");}
static Value historyCommand(Args a,const char* suffix){
    request(sessions.get(a[0])+suffix,"POST",object());
    return hajimu_bool(true);
}
static Value back(int,Args a){return historyCommand(a,"/back");}
static Value forward(int,Args a){return historyCommand(a,"/forward");}
static string tabId(json_object* v){
    auto id=jsonText(v,"タブIDが不正です");
    check(!id.empty() && id.find('\0')==string::npos,"タブIDが不正です");
    return id;
}
static vector<string> handles(json_object* v){
    check(json_object_is_type(v,json_type_array),"タブ一覧が不正です");
    vector<string> ids;
    for(size_t i=0;i<json_object_array_length(v);i++)
        ids.push_back(tabId(json_object_array_get_idx(v,i)));
    return ids;
}
static Value tabs(int,Args a){
    auto result=request(sessions.get(a[0])+"/window/handles","GET");
    auto ids=handles(result.get());
    auto out=hajimu_array();
    for(auto& id:ids) hajimu_array_push(&out,textValue(id));
    return out;
}
static Value currentTab(int,Args a){
    return textValue(tabId(request(sessions.get(a[0])+"/window","GET").get()));
}
static Value selectTab(const string& base,const string& id){
    check(!id.empty(),"タブIDが必要です");
    auto body=object();
    json_object_object_add(body.get(),"handle",json_object_new_string(id.c_str()));
    request(base+"/window","POST",body);
    return hajimu_bool(true);
}
static Value switchTab(int,Args a){return selectTab(sessions.get(a[0]),str(a[1]));}
static Value newTab(int,Args a){
    auto& base=sessions.get(a[0]);
    auto body=object();
    json_object_object_add(body.get(),"type",json_object_new_string("tab"));
    auto v=request(base+"/window/new","POST",body);
    check(json_object_is_type(v.get(),json_type_object),"タブ作成失敗");
    auto id=tabId(json_object_object_get(v.get(),"handle"));
    selectTab(base,id);
    return textValue(id);
}
static Value closeTab(int,Args a){
    auto& base=sessions.get(a[0]);
    auto before=handles(request(base+"/window/handles","GET").get());
    check(before.size()>1,"最後のタブは終了で閉じてください");
    auto after=handles(request(base+"/window","DELETE").get());
    check(!after.empty(),"残りのタブがありません");
    return selectTab(base,after.front());
}
static Value frame(Args a,json_object* id){
    auto body=object();
    json_object_object_add(body.get(),"id",id);
    request(sessions.get(a[0])+"/frame","POST",body);
    return hajimu_bool(true);
}
static Value switchFrame(int,Args a){
    auto id=elementId(a);
    auto ref=json_object_new_object();
    json_object_object_add(ref,"element-6066-11e4-a52e-4f735466cecf",json_object_new_string(id.c_str()));
    return frame(a,ref);
}
static Value defaultContent(int,Args a){return frame(a,nullptr);}
static Value parentFrame(int,Args a){return historyCommand(a,"/frame/parent");}

static Value waitClickable(int,Args a){
    using namespace chrono;
    auto url=sessions.get(a[0])+"/execute/sync";
    auto body=object();
    auto args=json_object_new_array();
    json_object_object_add(body.get(),"args",args);
    json_object_array_add(args,json_object_new_string(str(a[1]).c_str()));
    // Re-query on each poll so DOM replacement cannot leave a stale reference.
    json_object_object_add(body.get(),"script",json_object_new_string(R"JS(
        const el=document.querySelector(arguments[0]);
        if (!el || el.matches(':disabled') || el.closest('[inert],[aria-disabled="true"]')) return false;
        if (getComputedStyle(el).visibility !== 'visible') return false;
        for(let p=el;p;p=p.parentElement) if (+getComputedStyle(p).opacity===0) return false;
        el.scrollIntoView({block:'nearest',inline:'nearest',behavior:'instant'});
        const r=el.getClientRects()[0];
        if (!r || !r.width || !r.height) return false;
        const x=(Math.max(0,r.left)+Math.min(innerWidth,r.right))/2;
        const y=(Math.max(0,r.top)+Math.min(innerHeight,r.bottom))/2;
        return el.contains(document.elementFromPoint(x,y));
    )JS"));
    auto deadline=steady_clock::now()+milliseconds(integer(a[2],10,30000));
    for(;;){
        auto left=duration_cast<milliseconds>(deadline-steady_clock::now()).count();
        check(left>0,"操作可能待機がタイムアウトしました");
        auto v=request(url,"POST",body,long(left));
        check(json_object_is_type(v.get(),json_type_boolean),"操作状態が不正です");
        if(json_object_get_boolean(v.get())) return hajimu_bool(true);
        this_thread::sleep_until(min(deadline,steady_clock::now()+milliseconds(80)));
    }
}
static string decodeScreenshot(const string& encoded){
    static const string alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    check(!encoded.empty() && encoded.size()%4==0,"Base64長が不正です");
    string png;
    png.reserve(encoded.size()/4*3);
    unsigned bits=0,used=0,padding=0;
    for(char c:encoded){
        if(c=='='){++padding; continue;}
        auto digit=alphabet.find(c);
        if(padding || digit==string::npos) throw runtime_error("Base64文字が不正です");
        bits=(bits<<6)|unsigned(digit);
        used+=6;
        if(used>=8){
            used-=8;
            png.push_back(char((bits>>used)&255));
        }
    }
    check(padding<=2 && used==padding*2 && !(bits&((1u<<used)-1)),"Base64末尾が不正です");
    check(png.size()>=57 && !png.compare(0,8,"\x89PNG\r\n\x1a\n") &&
          !png.compare(8,8,"\0\0\0\rIHDR",8) &&
          !png.compare(png.size()-12,12,"\0\0\0\0IEND\xae\x42\x60\x82",12),"PNG応答が不正です");
    return png;
}
static Value screenshot(int,Args a){
    auto path=str(a[1]);
    check(fs::u8path(path).extension()==".png","保存先は.pngにしてください");
    auto v=request(sessions.get(a[0])+"/screenshot","GET");
    auto png=decodeScreenshot(jsonText(v.get(),"画像応答が不正です"));
    Output out(path);
    out.append(png.data(),png.size());
    return out.finish(false);
}
static Value refresh(int,Args a){return historyCommand(a,"/refresh");}
// W3C WebDriver の入力操作。送信先はこれまでと同じローカルのdriver。
static Value specialKey(int,Args a) {
    const map<string,string> keys={
        {"Enter","\uE007"},{"Tab","\uE004"},{"Escape","\uE00C"},{"Backspace","\uE003"},
        {"Delete","\uE017"},{"ArrowLeft","\uE012"},{"ArrowUp","\uE013"},
        {"ArrowRight","\uE014"},{"ArrowDown","\uE015"},{"Home","\uE011"},
        {"End","\uE010"},{"Space"," "}
    };
    auto key=keys.find(str(a[2]));
    check(key!=keys.end(),"未対応キー");
    auto body=object();
    json_object_object_add(body.get(),"text",json_object_new_string(key->second.c_str()));
    request(element(a)+"/value","POST",body);
    return hajimu_bool(true);
}
static void pointerMove(json_object* actions,json_object* origin,int x,int y,int duration){
    auto movement=json_object_new_object();
    json_object_object_add(movement,"type",json_object_new_string("pointerMove"));
    json_object_object_add(movement,"origin",origin);
    json_object_object_add(movement,"x",json_object_new_int(x));
    json_object_object_add(movement,"y",json_object_new_int(y));
    json_object_object_add(movement,"duration",json_object_new_int(duration));
    json_object_array_add(actions,movement);
}
static void pointerButton(json_object* actions,const char* type){
    auto event=json_object_new_object();
    json_object_object_add(event,"type",json_object_new_string(type));
    json_object_object_add(event,"button",json_object_new_int(0));
    json_object_array_add(actions,event);
}
template<bool touch> static Value drag(int,Args a){
    auto dx=integer(a[2],-4096,4096),dy=integer(a[3],-4096,4096);
    auto duration=integer(a[4],1,5000);
    auto id=elementId(a);
    auto body=object();
    auto list=json_object_new_array(),source=json_object_new_object(),params=json_object_new_object(),
         actions=json_object_new_array(),origin=json_object_new_object();
    json_object_object_add(body.get(),"actions",list);
    json_object_array_add(list,source);
    json_object_object_add(source,"type",json_object_new_string("pointer"));
    json_object_object_add(source,"id",json_object_new_string("hajimu-pointer"));
    json_object_object_add(source,"parameters",params);
    json_object_object_add(params,"pointerType",json_object_new_string(touch?"touch":"mouse"));
    json_object_object_add(source,"actions",actions);
    json_object_object_add(origin,"element-6066-11e4-a52e-4f735466cecf",json_object_new_string(id.c_str()));
    pointerMove(actions,origin,0,0,0);
    pointerButton(actions,"pointerDown");
    pointerMove(actions,json_object_new_string("pointer"),dx,dy,duration);
    pointerButton(actions,"pointerUp");
    auto endpoint=sessions.get(a[0])+"/actions";
    try{request(endpoint,"POST",body,10000);}
    catch(...){try{request(endpoint,"DELETE",{},3000);}catch(...){} throw;}
    request(endpoint,"DELETE",{},3000);
    return hajimu_bool(true);
}
static Value viewport(int,Args a){
    auto w=integer(a[1],320,3840),h=integer(a[2],240,2160);
    auto body=object();
    json_object_object_add(body.get(),"width",json_object_new_int(w));
    json_object_object_add(body.get(),"height",json_object_new_int(h));
    request(sessions.get(a[0])+"/window/rect","POST",body);
    return hajimu_bool(true);
}
static Value selectFile(int,Args a){
    auto name=str(a[2]);
    check(!name.empty()&&name.find_first_of("\r\n")==string::npos,"単一ファイルのパスが必要です");
    auto pathname=std::filesystem::absolute(std::filesystem::u8path(name));
    std::error_code ec;
    check(std::filesystem::is_regular_file(std::filesystem::symlink_status(pathname,ec))&&!ec,
          "通常ファイルが必要です");
    auto bytes=std::filesystem::file_size(pathname,ec);
    check(!ec&&bytes<=128u*1024*1024,"128MiBまでのファイルが必要です");
    auto target=element(a);
    auto type=request(target+"/property/type","GET");
    check(jsonText(type.get(),"入力タイプなし")=="file","file input専用です");
    auto full=pathname.u8string();
    check(full.find_first_of("\r\n")==string::npos,"パスに改行は使用不可");
    auto body=object();
    json_object_object_add(body.get(),"text",json_object_new_string(full.c_str()));
    request(target+"/value","POST",body);
    return hajimu_bool(true);
}
#include "input_evidence.hpp"
PLUGIN("hajimu_browser",
    API("ローカル試験開始","start_fixture_headless",fixtureHeadless,1),
    API("原文テキスト","literal_text",literalText,2),
    API("入力観測開始","observe_input",observeInput,2),
    API("入力証跡","input_evidence",inputEvidence,1),
    API("入力観測終了","end_input_observation",endObserve,1),
    API("入力安定待機","wait_input_stable",waitStable,3),API("要素待機","wait_for",waitFor,3),API("クリア","clear",clearElement,2),API("現在URL","current_url",currentUrl,1),API("クリック","click",clickElement,2),API("入力","type_text",inputText,3),API("本文","text",getText,2),API("開始","start",start,1),API("移動","navigate",go,2),API("題名","title",title,1),API("終了","quit",stop,1),
    API("ヘッドレス開始","start_headless",headless,1),
    API("要素数","count",countElements,2),
    API("属性","attribute",attribute,3),
    API("入力値","value",inputValue,2),
    API("有効","is_enabled",enabled,2),
    API("選択済み","is_selected",selected,2),
    API("戻る","back",back,1),
    API("進む","forward",forward,1),
    API("再読み込み","refresh",refresh,1),
    API("スクリーンショット","screenshot",screenshot,2),
    API("タブ一覧","tabs",tabs,1),
    API("現在タブ","current_tab",currentTab,1),
    API("新規タブ","new_tab",newTab,1),
    API("タブ切替","switch_tab",switchTab,2),
    API("タブを閉じる","close_tab",closeTab,1),
    API("フレーム切替","switch_frame",switchFrame,2),
    API("親フレーム","parent_frame",parentFrame,1),
    API("最上位フレーム","default_content",defaultContent,1),
    API("操作可能待機","wait_clickable",waitClickable,3),
    API("特殊キー","special_key",specialKey,3),
    API("ドラッグ","drag",drag<false>,5),
    API("タッチ移動","touch_drag",drag<true>,5),
    API("ウィンドウ寸法","window_size",viewport,3),
    API("ファイル選択","select_file",selectFile,3))
