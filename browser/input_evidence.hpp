#pragma once
// 入力の証跡は固定コードのみ。入力文字列・キー・URL・Cookieやパスワードは収集しない。
static Json fixedScript(const Value& session,const char* code,const string* selector=nullptr,long timeout=20000){
    auto body=object();
    json_object_object_add(body.get(),"script",json_object_new_string(code));
    auto args=json_object_new_array();json_object_object_add(body.get(),"args",args);
    if(selector)json_object_array_add(args,json_object_new_string(selector->c_str()));
    return request(sessions.get(session)+"/execute/sync","POST",body,timeout);
}
static Value literalText(int,Args a){
    auto selector=str(a[1]);
    check(selector.size()<=4096,"セレクタ上限");
    auto result=fixedScript(a[0],R"JS(
        const el=document.querySelector(arguments[0]);
        if(!el) return null;
        const value=el.textContent;
        if(value.length>131072) throw new Error("text budget");
        return value;
    )JS",&selector);
    check(bool(result),"対象がありません");
    return textValue(jsonText(result.get(),"原文テキストが取得できません"));
}
static constexpr const char *startObserverScript=R"JS(
    const key=Symbol.for("hajimu.browser.input-evidence.v1");
    const old=window[key];
    if(old)old.controller.abort();
    delete window[key];
    const selector=arguments[0], el=document.querySelector(selector);
    if(!el || el.matches("input[type=password]")) return false;
    const s={el,selector,controller:new AbortController(),events:[],total:0,
             composing:false,compositionSeen:false};
    window[key]=s;
    const names=["focusin","focusout","compositionstart","compositionupdate","compositionend",
                 "beforeinput","input","change","select"];
    for(const name of names)document.addEventListener(name,e=>{
        if(e.target!==s.el)return;
        if(s.el.matches("input[type=password]")){s.controller.abort();window[key]=null;return;}
        if(name==="compositionstart"||name==="compositionend"){
            s.compositionSeen=true;
            s.composing=name==="compositionstart";
        }
        s.total++;
        if(s.events.length>=128)s.events.shift();
        s.events.push([name,Boolean(e.isTrusted),typeof e.isComposing==="boolean"?e.isComposing:null]);
    },{capture:true,passive:true,signal:s.controller.signal});
    return true;
)JS";
static constexpr const char *snapshotScript=R"JS(
    const key=Symbol.for("hajimu.browser.input-evidence.v1");
    const s=window[key];
    if(!s) return null;
    const el=s.el;
    const same=el.isConnected&&document.querySelector(s.selector)===el;
    if(!same)return {target:"replaced"};
    const r=el.getBoundingClientRect();
    const password=el instanceof HTMLInputElement && el.type==="password";
    if(password){s.controller.abort();delete window[key];return {target:"private"};}
    // Selection positions are UTF-16 (DOM), not grapheme indices.
    const length=!password&&typeof el.value==="string"?el.value.length:null;
    const start=!password&&typeof el.selectionStart==="number"?el.selectionStart:null;
    const end=!password&&typeof el.selectionEnd==="number"?el.selectionEnd:null;
    const direction=!password&&typeof el.selectionDirection==="string"?el.selectionDirection:null;
    const entries=performance.getEntriesByType("resource");
    let last=0;
    for(let i=Math.max(0,entries.length-4096);i<entries.length;i++)last=Math.max(last,entries[i].responseEnd);
    // The performance buffer represents completed resource timing entries only.
    // It does not prove absence of in-flight requests.
    return {target:"current",focused:document.activeElement===el,
      disabled:el.matches(":disabled"),valueLength:length,selectionStart:start,selectionEnd:end,
      selectionDirection:direction,compositionSeen:s.compositionSeen,composing:s.composing,
      events:s.events,totalEvents:s.total,rect:[r.x,r.y,r.width,r.height],
      readyState:document.readyState,completedResourceEntries:entries.length,lastResourceEnd:last,
      timingTruncated:entries.length>4096};
)JS";
static Value observeInput(int,Args a){
    auto selector=str(a[1]);
    check(selector.size()<=4096,"セレクタ上限");
    auto result=fixedScript(a[0],startObserverScript,&selector);
    check(json_object_is_type(result.get(),json_type_boolean)&&json_object_get_boolean(result.get()),
          "観測対象がありません");
    return hajimu_bool(true);
}
static string snapshot(const Value& session,long timeout=20000){
    auto result=fixedScript(session,snapshotScript,nullptr,timeout);
    check(json_object_is_type(result.get(),json_type_object),"入力観測がありません");
    string out=json_object_to_json_string_ext(result.get(),JSON_C_TO_STRING_PLAIN);
    check(out.size()<=65536,"観測結果の容量上限");
    return out;
}
static Value inputEvidence(int,Args a){return textValue(snapshot(a[0]));}
static Value endObserve(int,Args a){
    auto result=fixedScript(a[0],R"JS(
        const key=Symbol.for("hajimu.browser.input-evidence.v1");
        const s=window[key];
        if(s){s.controller.abort();delete window[key];}
        return Boolean(s);
    )JS");
    check(json_object_is_type(result.get(),json_type_boolean),"観測終了が不正です");
    return hajimu_bool(json_object_get_boolean(result.get()));
}
static Value waitStable(int,Args a){
    using namespace chrono;
    int stable=integer(a[1],50,10000),timeout=integer(a[2],50,30000);
    check(stable<=timeout,"安定待ちの範囲が不正です");
    auto deadline=steady_clock::now()+milliseconds(timeout);
    auto unchanged=steady_clock::now();
    string previous;
    for(;;){
        auto remaining=duration_cast<milliseconds>(deadline-steady_clock::now()).count();
        check(remaining>0,"入力安定待機がタイムアウトしました");
        string now=snapshot(a[0],long(remaining));
        Json parsed(json_tokener_parse(now.c_str()),json_object_put);
        auto target=json_object_object_get(parsed.get(),"target");
        check(json_object_is_type(target,json_type_string)&&jsonText(target,"観測対象不正")=="current",
              "観測対象が置換されました");
        auto composing=json_object_object_get(parsed.get(),"composing");
        if(now!=previous||json_object_get_boolean(composing)){
            previous=now;unchanged=steady_clock::now();
        }else if(steady_clock::now()-unchanged>=milliseconds(stable)){
            return textValue(now);
        }
        this_thread::sleep_until(min(deadline,steady_clock::now()+milliseconds(50)));
    }
}
