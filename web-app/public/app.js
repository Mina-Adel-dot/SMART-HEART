const state={owner:null,devices:[],claimRequests:[],selected:null,messages:[],media:[],messageQuery:"",messageFilter:"all",capsules:[],socket:null,socketRetryTimer:null,socketRetryDelayMs:1000,socketGeneration:0,bootGeneration:0,refreshTimer:null,configuration:null,configVersion:0,health:null};
const $=id=>document.getElementById(id);
const api=async(path,options={})=>{const headers=new Headers(options.headers||{});if(!(options.body instanceof FormData)&&!headers.has("Content-Type"))headers.set("Content-Type","application/json");const response=await fetch(path,{...options,credentials:"same-origin",headers});if(!response.ok){let detail="Request failed";try{detail=(await response.json()).error||detail}catch{}const error=new Error(detail);error.status=response.status;throw error}return response.status===204?null:response.json()};
const notify=(message,success=false)=>{const el=$("notice");el.textContent=message;el.hidden=false;el.className=success?"notice success":"notice";};
const time=value=>{if(!value)return"—";const date=new Date(value);return Number.isNaN(date.getTime())?"—":date.toLocaleString()};
const online=device=>device.lastSeenAt&&Date.now()-new Date(device.lastSeenAt).getTime()<120000;
function rgbToHex(color){return"#"+[color.red,color.green,color.blue].map(value=>value.toString(16).padStart(2,"0")).join("")}
function hexToRgb(value){const hex=value.replace("#","");return{red:parseInt(hex.slice(0,2),16),green:parseInt(hex.slice(2,4),16),blue:parseInt(hex.slice(4,6),16)}}
function renderConfiguration(data){const config=data.config;state.configuration=config;state.configVersion=data.version;$("config-version").textContent="Version "+data.version;$("lighting-mode").value=config.lighting.mode;$("lighting-preset").value=config.lighting.preset;$("lighting-color").value=rgbToHex(config.lighting.color);$("lighting-brightness").value=config.lighting.brightness;$("brightness-value").textContent=config.lighting.brightness+"%";$("lighting-effect").value=config.lighting.effect;$("lighting-period").value=config.lighting.periodMs;$("ambient-enabled").checked=config.ambient.enabled;$("quiet-enabled").checked=config.ambient.quietHours.enabled;$("quiet-start").value=config.ambient.quietHours.start;$("quiet-end").value=config.ambient.quietHours.end;$("hide-previews").checked=config.privacy.hideSecretMessagePreviews;$("save-config").disabled=false;$("config-status").textContent=data.applyStatus==="applied"&&data.lastAckVersion===data.version?"Device confirmed version "+data.version:data.version===0?"Using default settings · not yet saved":"Saved version "+data.version+" · device application pending"}
async function loadConfiguration(){const selected=state.selected;if(!selected)return;$("save-config").disabled=true;$("config-status").textContent="Loading device settings…";try{const data=await api("/api/v1/devices/"+encodeURIComponent(selected)+"/config");if(state.selected===selected)renderConfiguration(data)}catch(error){if(state.selected===selected)$("config-status").textContent="Could not load settings: "+error.message}}
function renderDevices(){const root=$("devices");root.replaceChildren();$("device-count").textContent=state.devices.length+" registered";if(!state.devices.length){const p=document.createElement("p");p.className="muted small";p.textContent="No device is paired yet. Add your first SMART HEART device.";root.append(p);return}for(const device of state.devices){const button=document.createElement("button");button.type="button";button.className="device-card"+(device.id===state.selected?" selected":"");const top=document.createElement("div");top.className="device-top";const heart=document.createElement("span");heart.className="heart-dot";heart.textContent="♥";const status=document.createElement("span");status.className="small muted";const dot=document.createElement("i");dot.className="dot"+(online(device)?" online":"");status.append(dot,document.createTextNode(online(device)?"Recently seen":"Not recently seen"));top.append(heart,status);const title=document.createElement("h3");title.textContent=device.displayName;const meta=document.createElement("p");meta.textContent="Last seen "+time(device.lastSeenAt);button.append(top,title,meta);button.addEventListener("click",()=>selectDevice(device.id));root.append(button)}}
function renderDetails(){
  const d=state.devices.find(x=>x.id===state.selected);
  const lighting=state.health?.lightingStatus;
  $("selected-name").textContent=d?.displayName||"No device selected";
  $("selected-meta").textContent=d?"Your paired SMART HEART device.":"Select a device to inspect its connection.";
  $("detail-connection").textContent=d?(state.health?.connection==="connected"?"Live WebSocket connected":state.health?.connection==="disconnected"?"No live device session":"Checking live session…"):"—";
  $("detail-last-seen").textContent=time(state.health?.lastSeenAt||d?.lastSeenAt);
  $("detail-id").textContent=d?.id||"—";
  $("detail-sockets").textContent=d&&state.health?String(state.health.activeDeviceSockets):"—";
  $("detail-health-observed").textContent=state.health?time(state.health.observedAt):"—";
  $("lighting-status-rgb").textContent=lighting?lighting.output.red+", "+lighting.output.green+", "+lighting.output.blue:"No device report yet";
  $("lighting-status-effect").textContent=lighting?lighting.effect:"—";
  $("lighting-status-brightness").textContent=lighting?lighting.brightnessPercent+"%":"—";
  $("lighting-status-time").textContent=lighting?time(lighting.reportedAt):"—";
  $("lighting-status-swatch").style.backgroundColor=lighting?"rgb("+lighting.output.red+" "+lighting.output.green+" "+lighting.output.blue+")":"transparent";
  $("rotate-credential").disabled=!d;
}
function renderMessages(){
  const root=$("messages");
  root.replaceChildren();
  const query=state.messageQuery.trim().toLocaleLowerCase();
  const filtered=state.messages.filter(message=>{
    const matchesQuery=!query||[message.content,message.sender,message.ackStatus,message.delivery]
      .some(value=>String(value||"").toLocaleLowerCase().includes(query));
    const matchesFilter=state.messageFilter==="all"||
      (state.messageFilter==="owner"&&message.sender==="Web App")||
      (state.messageFilter==="device"&&message.sender!=="Web App")||
      (state.messageFilter==="pending"&&(message.delivery==="pending"||!message.ackStatus))||
      (state.messageFilter==="delivered"&&message.delivery==="delivered")||
      (state.messageFilter==="read"&&message.delivery==="read");
    return matchesQuery&&matchesFilter;
  });
  $("message-count").textContent=filtered.length===state.messages.length
    ?state.messages.length+" messages"
    :filtered.length+" of "+state.messages.length+" messages";
  if(!state.messages.length||!filtered.length){
    const empty=document.createElement("div");
    empty.className="empty";
    empty.textContent=!state.messages.length
      ?"No messages yet. Send the first one when you're ready."
      :"No memories match this search or filter.";
    root.append(empty);
    return;
  }
  const reactions=[
    ["heart","❤️","Heart"],
    ["love","🥰","Love"],
    ["hug","🫶","Hug"],
    ["kiss","😘","Kiss"],
    ["sparkles","✨","Sparkles"]
  ];
  let previousDay="";
  for(const message of filtered){
    const day=new Date(message.createdAt).toLocaleDateString();
    if(day!==previousDay){
      const divider=document.createElement("div");
      divider.className="timeline-day";
      divider.textContent=day;
      root.append(divider);
      previousDay=day;
    }
    const bubble=document.createElement("article");
    bubble.className="message"+(message.sender==="Web App"?" owner":"");
    const body=document.createElement("div");
    body.className="body";
    body.textContent=message.content;
    const meta=document.createElement("div");
    meta.className="meta";
    meta.textContent=(message.sender||"SMART HEART")+" · "+time(message.createdAt)+" · "+(message.ackStatus||message.delivery||"pending");
    const reactionRow=document.createElement("div");
    reactionRow.className="reaction-row";
    for(const [id,emoji,label] of reactions){
      const button=document.createElement("button");
      button.type="button";
      button.className="reaction-button"+(message.reaction===id?" active":"");
      button.textContent=emoji;
      button.title=label;
      button.setAttribute("aria-label",label+" reaction");
      button.setAttribute("aria-pressed",String(message.reaction===id));
      const renderedDeviceId=state.selected;
      button.addEventListener("click",async()=>{
        // A rendered message belongs to the device selected at render time.
        // Ignore stale controls after a fast device switch instead of sending
        // the old message ID to whichever device happens to be selected now.
        if(!renderedDeviceId||state.selected!==renderedDeviceId)return;
        try{
          await api("/api/v1/devices/"+encodeURIComponent(renderedDeviceId)+"/messages/"+encodeURIComponent(message.messageId)+"/reaction",{
            method:"PUT",
            body:JSON.stringify({reaction:message.reaction===id?null:id})
          });
          if(state.selected===renderedDeviceId)await loadMessages();
        }catch(error){
          if(state.selected===renderedDeviceId)notify("Reaction was not saved: "+error.message);
        }
      });
      reactionRow.append(button);
    }
    bubble.append(body,meta,reactionRow);
    root.append(bubble);
  }
  root.scrollTop=root.scrollHeight;
}
async function loadHealth(){const selected=state.selected;if(!selected){state.health=null;renderDetails();return}try{const health=await api("/api/v1/devices/"+encodeURIComponent(selected)+"/health");if(state.selected!==selected)return;state.health=health;renderDetails()}catch(error){if(state.selected===selected){state.health=null;$("detail-connection").textContent="Health unavailable";$("detail-sockets").textContent="—";$("detail-health-observed").textContent="—"}}}
async function loadMessages(){const selected=state.selected;if(!selected)return;const data=await api("/api/v1/devices/"+encodeURIComponent(selected)+"/messages");if(state.selected!==selected)return;state.messages=data.messages||[];renderMessages()}
async function loadMedia(){const selected=state.selected;if(!selected){state.media=[];renderMedia();return}try{const data=await api("/api/v1/devices/"+encodeURIComponent(selected)+"/media");if(state.selected!==selected)return;state.media=data.media||[];renderMedia()}catch(error){if(state.selected===selected){state.media=[];renderMedia();notify("Could not load photo memories: "+error.message)}}}
function renderMedia(){const root=$("media-gallery");if(!root)return;root.replaceChildren();if(!state.media.length){const empty=document.createElement("div");empty.className="empty";empty.textContent="No photo memories yet.";root.append(empty);return}for(const media of state.media){const card=document.createElement("article");card.className="media-card";const image=document.createElement("img");image.loading="lazy";image.alt="Photo memory saved "+time(media.createdAt);image.src="/api/v1/devices/"+encodeURIComponent(media.deviceId)+"/media/"+encodeURIComponent(media.mediaId)+"/preview";const meta=document.createElement("div");meta.className="media-meta";const date=document.createElement("strong");date.textContent=time(media.createdAt);const status=document.createElement("span");status.textContent=({uploaded:"Uploaded · waiting for queue",queued:"Queued for device",downloading:"Downloading to device",stored:"Stored on device",displayed:"Displayed on device",failed:"Device delivery failed"})[media.state]||"Photo status unavailable";meta.append(date,status);card.append(image,meta);root.append(card)}}
async function normalizePhoto(file){const bitmap=await createImageBitmap(file);try{if(bitmap.width<1||bitmap.height<1||bitmap.width>12000||bitmap.height>12000)throw new Error("Image dimensions are not supported");const scale=Math.min(1,4096/Math.max(bitmap.width,bitmap.height));const canvas=document.createElement("canvas");canvas.width=Math.max(1,Math.round(bitmap.width*scale));canvas.height=Math.max(1,Math.round(bitmap.height*scale));const context=canvas.getContext("2d",{alpha:false});if(!context)throw new Error("Image conversion is unavailable");context.drawImage(bitmap,0,0,canvas.width,canvas.height);const blob=await new Promise(resolve=>canvas.toBlob(resolve,"image/jpeg",0.86));if(!blob)throw new Error("Could not convert this photo to JPEG");if(blob.size>10*1024*1024)throw new Error("Converted photo is larger than 10 MB");return new File([blob],"memory.jpg",{type:"image/jpeg"})}finally{bitmap.close()}}

function renderCapsules(){
  const root=$("capsules");
  root.replaceChildren();
  $("capsule-count").textContent=state.capsules.length+" capsules";
  if(!state.capsules.length){
    const empty=document.createElement("div");
    empty.className="empty";
    empty.textContent="No time capsules yet. Leave a message for the future.";
    root.append(empty);
    return;
  }
  for(const capsule of state.capsules){
    const card=document.createElement("article");
    card.className="capsule-card "+capsule.status;
    const heading=document.createElement("div");
    heading.className="capsule-card-heading";
    const title=document.createElement("h3");
    title.textContent=capsule.title;
    const status=document.createElement("span");
    status.className="capsule-status "+capsule.status;
    status.textContent=capsule.status==="unlocked"?"Unlocked":"Sealed";
    heading.append(title,status);
    const meta=document.createElement("p");
    meta.className="muted tiny";
    meta.textContent=(capsule.status==="unlocked"?"Unlocked on ":"Opens ")+time(capsule.unlockAt);
    card.append(heading,meta);
    if(capsule.status==="unlocked"){
      const content=document.createElement("p");
      content.className="capsule-content";
      content.textContent=capsule.content||"";
      card.append(content);
    }else{
      const sealed=document.createElement("p");
      sealed.className="capsule-sealed";
      sealed.textContent="This memory is sealed until its chosen date.";
      card.append(sealed);
    }
    root.append(card);
  }
}
async function loadCapsules(){
  const selected=state.selected;
  if(!selected){state.capsules=[];renderCapsules();$("create-capsule").disabled=true;return}
  try{
    const data=await api("/api/v1/devices/"+encodeURIComponent(selected)+"/time-capsules");
    if(state.selected===selected){state.capsules=data.capsules||[];renderCapsules();$("create-capsule").disabled=false;}
  }catch(error){
    if(state.selected===selected)$("capsules").textContent="Could not load time capsules: "+error.message;
  }
}
function closeSocket(){
  state.socketGeneration+=1;
  if(state.socketRetryTimer){clearTimeout(state.socketRetryTimer);state.socketRetryTimer=null;}
  if(state.socket){const socket=state.socket;state.socket=null;socket.close();}
}
function connectSocket(){
  closeSocket();
  const selected=state.selected;
  if(!selected)return;
  const generation=state.socketGeneration;
  const protocol=location.protocol==="https:"?"wss:":"ws:";
  const socket=new WebSocket(protocol+"//"+location.host+"/ws/owner/devices/"+encodeURIComponent(selected));
  state.socket=socket;
  const scheduleReconnect=()=>{
    if(generation!==state.socketGeneration||state.selected!==selected)return;
    if(state.socketRetryTimer)return;
    const delay=state.socketRetryDelayMs;
    state.socketRetryDelayMs=Math.min(30000,Math.max(1000,delay*2));
    state.socketRetryTimer=setTimeout(()=>{
      state.socketRetryTimer=null;
      if(generation===state.socketGeneration&&state.selected===selected)connectSocket();
    },delay);
  };
  socket.addEventListener("open",()=>{
    if(generation!==state.socketGeneration)return;
    state.socketRetryDelayMs=1000;
    $("connection").textContent="Cloud live link";
    $("connection").className="status-pill online";
    // Reconcile state after every initial connection or reconnect so messages,
    // media, settings and capsules created while offline are not missed.
    void Promise.allSettled([
      loadMessages(),
      loadMedia(),
      loadHealth(),
      loadConfiguration(),
      loadCapsules()
    ]);
  });
  socket.addEventListener("message",async event=>{
    if(generation!==state.socketGeneration)return;
    try{
      const frame=JSON.parse(event.data);
      if(frame.type==="message.acknowledged"||frame.type==="device.message.created"){
        await loadMessages();
        if(frame.type==="device.message.created")notify("A quick action arrived from your device.",true);
      }
      if(frame.type==="message.reaction.updated")await loadMessages();
      if(frame.type==="media.status.updated")await loadMedia();
      if(frame.type==="lighting.status.updated"&&frame.payload?.deviceId===selected){
        state.health={...(state.health||{}),lightingStatus:frame.payload};
        renderDetails();
      }
      if(frame.type==="device.configuration.acknowledged"&&frame.payload?.version===state.configVersion){
        $("config-status").textContent=frame.payload.status==="applied"?"Device confirmed settings version "+frame.payload.version:"Device rejected settings version "+frame.payload.version+(frame.payload.errorCode?" · "+frame.payload.errorCode:"");
      }
    }catch(error){console.error(error)}
  });
  socket.addEventListener("close",()=>{
    if(generation!==state.socketGeneration)return;
    if(state.socket===socket)state.socket=null;
    $("connection").textContent="Cloud live link paused · reconnecting";
    $("connection").className="status-pill offline";
    scheduleReconnect();
  });
  socket.addEventListener("error",()=>{
    if(generation!==state.socketGeneration)return;
    $("connection").textContent="Cloud connection issue · reconnecting";
    $("connection").className="status-pill offline";
    try{socket.close()}catch{}
  });
}
function renderClaimRequests(){
  const root=$("claim-requests");
  root.replaceChildren();
  if(!state.claimRequests.length){
    const empty=document.createElement("p");
    empty.className="muted small";
    empty.textContent="No device setup requests are waiting for approval.";
    root.append(empty);
    return;
  }
  for(const request of state.claimRequests){
    const card=document.createElement("article");
    card.className="claim-request-card";
    const title=document.createElement("strong");
    title.textContent=request.displayName||"SMART HEART device";
    const phrase=document.createElement("code");
    phrase.className="claim-phrase";
    phrase.textContent=request.comparisonPhrase;
    const detail=document.createElement("p");
    detail.className="muted small";
    detail.textContent="Ask the recipient to confirm this exact phrase through a separate private channel. Expires "+time(new Date(request.expiresAt*1000).toISOString())+".";
    const actions=document.createElement("div");
    actions.className="claim-actions";
    const approve=document.createElement("button");
    approve.type="button";approve.className="button primary";approve.textContent="Approve";
    approve.addEventListener("click",async()=>{
      const confirmedPhrase=prompt("Ask the recipient to read their comparison phrase. Type the exact phrase shown above to approve:");
      if(confirmedPhrase===null)return;
      if(confirmedPhrase!==request.comparisonPhrase){notify("Phrase does not match. The request was not approved.");return}
      approve.disabled=true;
      try{await api("/api/v1/device-claims/requests/"+encodeURIComponent(request.requestId)+"/approve",{method:"POST",body:JSON.stringify({comparisonPhrase:confirmedPhrase})});notify("Device request approved. The device can now finish pairing.",true);await loadClaimRequests()}
      catch(error){notify("Approval failed: "+error.message);approve.disabled=false}
    });
    const reject=document.createElement("button");
    reject.type="button";reject.className="button ghost";reject.textContent="Reject";
    reject.addEventListener("click",async()=>{
      if(!confirm("Reject this device setup request?"))return;
      reject.disabled=true;
      try{await api("/api/v1/device-claims/requests/"+encodeURIComponent(request.requestId)+"/reject",{method:"POST"});notify("Device setup request rejected.",true);await loadClaimRequests()}
      catch(error){notify("Could not reject request: "+error.message);reject.disabled=false}
    });
    actions.append(approve,reject);
    card.append(title,phrase,detail,actions);
    root.append(card);
  }
}
async function loadClaimRequests(){
  if(!state.owner)return;
  try{const result=await api("/api/v1/device-claims/requests");state.claimRequests=result.requests||[];renderClaimRequests()}
  catch(error){if(error.status===401){state.owner=null;return}notify("Could not refresh setup requests: "+error.message)}
}
async function selectDevice(id){state.selected=id;state.health=null;renderDevices();renderDetails();await loadMessages();await loadMedia();await loadHealth();await loadConfiguration();await loadCapsules();connectSocket();}
async function loadDevices(generation=state.bootGeneration){const data=await api("/api/v1/devices");if(generation!==state.bootGeneration)return;state.devices=data.devices||[];if(state.selected&&!state.devices.some(d=>d.id===state.selected))state.selected=null;if(!state.selected&&state.devices.length)state.selected=state.devices[0].id;renderDevices();renderDetails();if(state.selected){await loadMessages();await loadMedia();await loadHealth();await loadConfiguration();await loadCapsules();connectSocket()}else{renderMessages();state.media=[];renderMedia();state.capsules=[];renderCapsules();$("create-capsule").disabled=true;state.configuration=null;state.configVersion=0;$("save-config").disabled=true;$("config-status").textContent="Choose a device to load its settings."}}
async function boot(){const generation=++state.bootGeneration;try{const me=await api("/api/v1/auth/me");if(generation!==state.bootGeneration)return;state.owner=me.owner;$("owner-email").textContent=me.owner.email;$("signed-out").hidden=true;$("dashboard").hidden=false;$("connection").textContent="Signed in";$("connection").className="status-pill online";await loadDevices(generation);await loadClaimRequests();}catch(error){if(generation!==state.bootGeneration)return;if(error.status===401||error.status===403){$("dashboard").hidden=true;$("signed-out").hidden=false;$("connection").textContent="Sign-in required";$("connection").className="status-pill offline"}else{notify("Could not reach SMART HEART Cloud. Check your connection and retry.");$("signed-out").hidden=false;$("dashboard").hidden=true}}}
$("message-search").addEventListener("input",event=>{state.messageQuery=event.target.value;renderMessages()});
$("message-filter").addEventListener("change",event=>{state.messageFilter=event.target.value;renderMessages()});
$("refresh").addEventListener("click",()=>boot());
$("refresh-claims").addEventListener("click",()=>loadClaimRequests());
$("login-form").addEventListener("submit",async event=>{
  event.preventDefault();
  const username=$("login-username").value.trim();
  const password=$("login-password").value;
  $("login-submit").disabled=true;
  $("login-status").textContent="Signing in securely…";
  try{
    await api("/api/v1/auth/login",{method:"POST",body:JSON.stringify({username,password})});
    $("login-password").value="";
    $("login-status").textContent="Sign-in successful. Loading your memories…";
    await boot();
  }catch(error){
    $("login-status").textContent=error.message==="invalid_credentials"?"Username or password is incorrect.": "Sign-in failed: "+error.message;
  }finally{$("login-submit").disabled=false}
});
$("show-setup").addEventListener("click",()=>{
  $("login-form").hidden=true;
  $("show-setup").hidden=true;
  $("setup-form").hidden=false;
  $("setup-status").textContent="";
});
$("cancel-setup").addEventListener("click",()=>{
  $("setup-form").hidden=true;
  $("login-form").hidden=false;
  $("show-setup").hidden=false;
});
$("setup-form").addEventListener("submit",async event=>{
  event.preventDefault();
  const secret=$("setup-secret").value;
  const username=$("setup-username").value.trim();
  const password=$("setup-password").value;
  $("setup-submit").disabled=true;
  $("setup-status").textContent="Initializing the owner account…";
  try{
    const result=await api("/api/v1/auth/setup",{
      method:"POST",
      headers:{"X-Owner-Bootstrap-Secret":secret},
      body:JSON.stringify({username,password})
    });
    $("setup-secret").value="";
    $("setup-password").value="";
    $("setup-form").hidden=true;
    $("login-form").hidden=false;
    $("show-setup").hidden=false;
    $("login-username").value=result.username;
    $("login-status").textContent="Owner account initialized. Sign in with your new password.";
  }catch(error){
    $("setup-status").textContent=error.message==="invalid_setup_secret"?"The bootstrap secret is incorrect.":"Setup failed: "+error.message;
  }finally{$("setup-submit").disabled=false}
});
$("logout").addEventListener("click",async()=>{
  try{await api("/api/v1/auth/logout",{method:"POST"})}catch{}
  closeSocket();
  state.owner=null;
  state.devices=[];
  state.claimRequests=[];
  state.selected=null;
  renderClaimRequests();
  await boot();
});
$("add-device").addEventListener("click",()=>$("device-dialog").showModal());
$("device-form").addEventListener("submit",async event=>{event.preventDefault();const submit=$("device-form").querySelector("button[type=submit]");submit.disabled=true;try{const result=await api("/api/v1/device-claims",{method:"POST",body:JSON.stringify({displayName:$("device-name").value.trim()})});$("device-dialog").close();$("setup-code-value").textContent=result.setupCode;$("setup-code-expiry").textContent="Expires at "+time(result.expiresAt)+" · valid for 15 minutes";$("copy-setup-code").textContent="Copy setup code";$("setup-code-dialog").showModal();notify("Setup code created. The device will wait for your approval after the phrase check.",true)}catch(error){notify("Could not create setup code: "+error.message)}finally{submit.disabled=false}});
$("copy-setup-code").addEventListener("click",async()=>{try{await navigator.clipboard.writeText($("setup-code-value").textContent);$("copy-setup-code").textContent="Copied"}catch{notify("Clipboard access was blocked. Select and copy the setup code manually.")}});
$("composer").addEventListener("submit",async event=>{event.preventDefault();if(!state.selected)return;const content=$("message-input").value.trim();if(!content)return;$("send").disabled=true;try{await api("/api/v1/devices/"+encodeURIComponent(state.selected)+"/messages",{method:"POST",headers:{"Idempotency-Key":crypto.randomUUID()},body:JSON.stringify({sender:"Web App",content})});$("message-input").value="";await loadMessages();notify("Message saved and queued for delivery.",true)}catch(error){notify("Message was not sent: "+error.message)}finally{$("send").disabled=false}});
$("photo-file").addEventListener("change",()=>{const file=$("photo-file").files?.[0];$("upload-photo").disabled=!file;$("photo-preview").replaceChildren();$("photo-preview").hidden=!file;if(file){const image=document.createElement("img");image.alt="Selected photo preview";const previewUrl=URL.createObjectURL(file);image.addEventListener("load",()=>URL.revokeObjectURL(previewUrl),{once:true});image.src=previewUrl;$("photo-preview").append(image);$("photo-upload-status").textContent="Selected: "+file.name}});
$("photo-upload-form").addEventListener("submit",async event=>{event.preventDefault();const source=$("photo-file").files?.[0];if(!state.selected||!source)return;const button=$("upload-photo");button.disabled=true;button.textContent="Preparing…";try{const file=await normalizePhoto(source);const form=new FormData();form.append("file",file);button.textContent="Uploading…";$("photo-upload-status").textContent="Uploading securely…";const response=await fetch("/api/v1/devices/"+encodeURIComponent(state.selected)+"/media",{method:"POST",credentials:"same-origin",body:form});let result={};if(!response.ok){let code="upload_failed";try{code=(await response.json()).error||code}catch{}throw new Error(code)}try{result=await response.json()}catch{}$("photo-upload-form").reset();$("photo-preview").replaceChildren();$("photo-preview").hidden=true;$("photo-upload-status").textContent=result.deliveryQueued?"Photo stored privately; delivery command queued. Waiting for the device to download and display it.":"Photo stored privately; delivery could not be queued. It will remain in your cloud gallery.";await loadMedia();notify(result.deliveryQueued?"Photo stored and delivery queued; display is not confirmed yet.":"Photo stored in private cloud; device delivery is still pending.",Boolean(result.media))}catch(error){$("photo-upload-status").textContent="Upload failed: "+error.message;notify("Photo was not uploaded: "+error.message)}finally{button.disabled=!$("photo-file").files?.length;button.textContent="Upload photo"}});

$("rotate-credential").addEventListener("click",async()=>{if(!state.selected||!confirm("Rotate this device credential? The old credential stops working immediately. You must provision the new credential on the device."))return;try{const result=await api("/api/v1/devices/"+encodeURIComponent(state.selected)+"/credential/rotate",{method:"POST"});$("credential-value").textContent=result.credential;$("credential-dialog").showModal();notify("Credential rotated. Update the device securely now.",true)}catch(error){notify("Credential rotation failed: "+error.message)}});

$("capsule-form").addEventListener("submit",async event=>{
  event.preventDefault();
  if(!state.selected)return;
  const title=$("capsule-title").value.trim();
  const content=$("capsule-content").value.trim();
  const localUnlock=$("capsule-unlock").value;
  if(!title||!content||!localUnlock)return;
  const unlockAt=new Date(localUnlock).toISOString();
  $("create-capsule").disabled=true;
  try{
    await api("/api/v1/devices/"+encodeURIComponent(state.selected)+"/time-capsules",{
      method:"POST",
      body:JSON.stringify({title,content,unlockAt})
    });
    $("capsule-form").reset();
    await loadCapsules();
    notify("Your time capsule is sealed until "+time(unlockAt)+".",true);
  }catch(error){
    notify("Time capsule was not saved: "+error.message);
  }finally{$("create-capsule").disabled=!state.selected}
});
function localDateTimeValue(date){
  return new Date(date.getTime()-date.getTimezoneOffset()*60000).toISOString().slice(0,16);
}
$("capsule-unlock").min=localDateTimeValue(new Date(Date.now()+60000));
$("capsule-unlock").value=localDateTimeValue(new Date(Date.now()+24*60*60*1000));
$("lighting-brightness").addEventListener("input",()=>{$("brightness-value").textContent=$("lighting-brightness").value+"%"});
$("config-form").addEventListener("submit",async event=>{
  event.preventDefault();
  if(!state.selected||!state.configuration)return;
  const config={
    schemaVersion:1,
    lighting:{
      mode:$("lighting-mode").value,
      preset:$("lighting-preset").value,
      color:hexToRgb($("lighting-color").value),
      brightness:Number($("lighting-brightness").value),
      effect:$("lighting-effect").value,
      periodMs:Number($("lighting-period").value)
    },
    ambient:{
      enabled:$("ambient-enabled").checked,
      quietHours:{enabled:$("quiet-enabled").checked,start:$("quiet-start").value,end:$("quiet-end").value}
    },
    privacy:{
      pinEnabled:state.configuration.privacy.pinEnabled,
      hideSecretMessagePreviews:$("hide-previews").checked
    }
  };
  $("save-config").disabled=true;
  $("config-status").textContent="Saving versioned settings…";
  try{
    const result=await api("/api/v1/devices/"+encodeURIComponent(state.selected)+"/config",{
      method:"PUT",
      body:JSON.stringify({expectedVersion:state.configVersion,config})
    });
    state.configVersion=result.version;
    state.configuration=result.config;
    $("config-version").textContent="Version "+result.version;
    $("config-status").textContent=result.delivery==="pushed"?"Sent to connected device · awaiting application confirmation":"Saved securely · device will sync after reconnect";
    notify("Settings saved as version "+result.version+".",true);
  }catch(error){
    if(error.status===409){await loadConfiguration();notify("Settings changed elsewhere. Latest version reloaded; review and save again.");}
    else{$("config-status").textContent="Settings were not saved: "+error.message;notify("Settings were not saved: "+error.message);}
  }finally{$("save-config").disabled=false}
});

boot();
setInterval(()=>{if(state.owner){loadClaimRequests();if(state.selected){loadCapsules();loadHealth()}}},15000);
