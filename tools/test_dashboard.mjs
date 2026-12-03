// Tests the shipped scripts with a small DOM/event harness. No browser or board emulation.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
class Element {
  constructor() { this.textContent=''; this.className=''; this.children=[]; this.attributes={}; this.events={}; this.dataset={}; this.value=''; this.hidden=false; this.disabled=false; this.checked=false; this.open=false; }
  append(...items) { this.children.push(...items); }
  replaceChildren(...items) { this.children=items; }
  setAttribute(key,value) { this.attributes[key]=value; }
  removeAttribute(key) { delete this.attributes[key]; }
  addEventListener(name,callback) { this.events[name]=callback; }
  focus() {}
  reset() {}
  showModal() { this.open=true; }
  close() { if (!this.open) return; this.open=false; this.events.close?.(); }
  querySelector() { return this.button ??= new Element(); }
  get classList() {
    const node=this;
    return {
      add(name) { const set=new Set(node.className.split(' ').filter(Boolean)); set.add(name); node.className=[...set].join(' '); },
      remove(name) { node.className=node.className.split(' ').filter(x=>x!==name).join(' '); },
      toggle(name,on) { if(on)this.add(name);else this.remove(name); }
    };
  }
}
const base = new URL('../main/web/assets/',import.meta.url);
const html=fs.readFileSync(new URL('index.html',base),'utf8');
const elements=new Map();
for(const match of html.matchAll(/<[\w-]+\b[^>]*\bid="([^"]+)"[^>]*>/g)) {
  assert(!elements.has(match[1]),`Duplicate id ${match[1]}`);
  const element=new Element(); element.disabled=/\bdisabled\b/.test(match[0]);element.hidden=/\bhidden\b/.test(match[0]);
  const screen=match[0].match(/data-screen="([^"]+)"/);if(screen)element.dataset.screen=screen[1];
  elements.set(match[1],element);
}
const get=id=>{assert(elements.has(id),`Missing HTML element ${id}`);return elements.get(id);};
const links=[...html.matchAll(/data-page="([^"]+)"/g)].map(match=>{const e=new Element();e.dataset.page=match[1];return e;});
const screens=[...elements.values()].filter(e=>e.dataset.screen);
const document={hidden:false,body:new Element(),events:{},getElementById:get,createElement:()=>new Element(),
  querySelectorAll:selector=>selector==='[data-screen]'?screens:selector==='[data-page]'?links:[],
  addEventListener(name,callback){this.events[name]=callback;}};
const listeners={};
const window={addEventListener(name,callback){(listeners[name]??=[]).push(callback);},
  dispatchEvent(event){for(const callback of listeners[event.type]||[])callback(event);},scrollTo(){}};
class CustomEvent{constructor(type,options={}){this.type=type;this.detail=options.detail;}}
const location={hash:'#/overview'};
const fixture={connected:true,ap_started:true,sharing:true,sharing_configured:true,internet_verified:true,hidden:true,
  router_ssid:'Router',ap_ssid:'Hidden hotspot',router_ip:'192.168.68.118',gateway:'192.168.68.1',ap_ip:'192.168.50.1',dns:'192.168.68.1',rssi:-64,channel:3,bandwidth_mhz:20,max_clients:4,
  uptime_seconds:8024,free_heap_bytes:172032,clients_available:true,clients:[{mac:'aa:f8:ad:88:91:78',rssi:-43},{mac:'bc:11:22:33:44:55',rssi:-68}]};
const settings={router_ssid:'Router',ap_ssid:'Hidden hotspot',hidden:true,sharing:true,power_save:false,max_clients:4,channel:1,bandwidth:20};
const adminKey='PREVIEW_ONLY_DEMO_KEY'; // Test fixture only.
let next=structuredClone(fixture), reject=false, rules=[], posts=[];
const timers=new Map();let timerId=0;
const response=(status,json)=>({ok:status>=200&&status<300,status,json:async()=>structuredClone(json)});
const context=vm.createContext({window,document,location,CustomEvent,TextEncoder,console,AbortController,Date,
 setTimeout:(callback,ms)=>{const id=++timerId;timers.set(id,{callback,ms});return id;},clearTimeout:id=>timers.delete(id),
 fetch:async(path,options={})=>{
  if(reject)throw new Error('offline');
  if(path==='/api/status')return response(200,next);
  if(options.headers?.['X-Relay-Key']!==adminKey)return response(401,{message:'Invalid admin key'});
  if(options.method==='POST'){
   const body=JSON.parse(options.body); posts.push({path,body});
   if(path==='/api/client'&&body.action==='save'){
    const index=rules.findIndex(r=>r.mac===body.mac);const rule={mac:body.mac,name:body.name,blocked:body.blocked};
    if(index<0)rules.push(rule);else rules[index]=rule;
   }
   if(path==='/api/client'&&body.action==='forget')rules=rules.filter(r=>r.mac!==body.mac);
   return response(path==='/api/client'?200:202,{message:'Accepted'});
  }
  if(path==='/api/settings')return response(200,settings);
  if(path==='/api/clients')return response(200,{rules,limit:32});
  return response(404,{message:'Unknown route'});
 }});
for(const script of ['js/navigation.js','js/admin.js','js/devices.js','js/settings.js','app.js']) vm.runInContext(fs.readFileSync(new URL(script,base),'utf8'),context,{filename:script});
const settle=async()=>{for(let i=0;i<4;i++)await new Promise(resolve=>setImmediate(resolve));};
const event={preventDefault(){}};
await settle();
assert.equal(screens.filter(s=>!s.hidden).length,1);
assert.equal(get('screen-overview').hidden,false);
location.hash='#/devices';window.dispatchEvent(new CustomEvent('hashchange'));
assert.equal(get('screen-devices').hidden,false);assert.equal(get('screen-overview').hidden,true);
assert.equal(links.find(l=>l.dataset.page==='devices').attributes['aria-current'],'page');
location.hash='#/missing';window.dispatchEvent(new CustomEvent('hashchange'));
assert.equal(get('screen-overview').hidden,false);
assert.equal(get('hero-title').textContent,'Your network, extended.');
assert.equal(get('device-list').children.length,2);
assert.equal(get('settings-fields').disabled,true);
assert.equal(get('device-list').children[0].children[2].children[0].disabled,true);
get('device-search').value='44:55';get('device-search').events.input();assert.equal(get('device-list').children.length,1);
get('device-search').value='';get('device-search').events.input();
get('admin-key').value='ADMIN123';await get('admin-form').events.submit(event);await settle();
assert.equal(window.RelayAdmin.unlocked(),false);assert.match(get('admin-feedback').textContent,/Invalid/);
get('admin-key').value=adminKey;await get('admin-form').events.submit(event);await settle();
assert.equal(window.RelayAdmin.unlocked(),true);assert.equal(get('admin-key').value,'');
assert.equal(get('settings-fields').disabled,false);assert.equal(get('router-password').value,'');
get('router-ssid').value='Unsaved name';get('settings-form').events.input();await vm.runInContext('refresh()',context);
assert.equal(get('router-ssid').value,'Unsaved name'); // Polling must not overwrite edits.
get('discard-settings').events.click();assert.equal(get('router-ssid').value,'Router');
get('device-list').children[0].children[2].children[0].events.click();
assert.equal(get('device-dialog').open,true);
get('edit-device-name').value='Living room TV';get('edit-device-blocked').checked=true;
let submission=get('device-edit-form').events.submit(event);await settle();
assert.equal(get('confirm-dialog').open,true);assert.match(get('confirm-message').textContent,/current device/);
get('confirm-accept').events.click();await submission;await settle();
assert.equal(rules[0].blocked,true);assert.equal(rules[0].name,'Living room TV');
get('device-search').value='living';get('device-search').events.input();assert.equal(get('device-list').children.length,1);
get('device-search').value='';get('device-search').events.input();
const before=posts.length;
let disconnect=get('device-list').children[0].children[2].children[1].events.click();await settle();
get('confirm-cancel').events.click();await disconnect;assert.equal(posts.length,before);
get('saved-devices').children[0].children[2].children[0].events.click();
get('edit-device-blocked').checked=false;await get('device-edit-form').events.submit(event);await settle();
assert.equal(rules[0].blocked,false);
get('router-ssid').value='x'.repeat(33);await get('settings-form').events.submit(event);
assert.match(get('settings-feedback').textContent,/1-32/);assert.equal(posts.length,before+1);
get('discard-settings').events.click();
next={...fixture,connected:false,sharing:false,internet_verified:false,rssi:null,clients:[]};await vm.runInContext('refresh()',context);
assert.equal(get('hero-title').textContent,'Waiting for your router.');assert.equal(get('signal-value').textContent,'\u2014');
assert.equal(get('signal-line').attributes.points,'');
reject=true;await vm.runInContext('refresh()',context);assert.equal(get('live-state').textContent,'Offline');assert.match(get('notice').textContent,/outdated/);
reject=false;next={...fixture,ap_ssid:'<img src=x onerror=alert(1)>'};await vm.runInContext('refresh()',context);
assert.equal(get('hotspot-name').textContent,next.ap_ssid);assert.equal(get('notice').hidden,true);
get('pause').events.click();assert.equal([...timers.values()].filter(t=>t.ms===5000).length,0);
await vm.runInContext('refresh()',context);assert.equal(get('live-state').textContent,'Paused');
get('pause').events.click();await settle();assert.equal(get('live-state').textContent,'Live \u00b7 5s');
get('ap-ssid').value='New hidden network';get('ap-password').value='new-password-123';get('hidden-network').checked=true;get('bandwidth').value='40';
submission=get('settings-form').events.submit(event);await settle();
assert.equal(get('confirm-dialog').open,true);assert(!get('confirm-message').textContent.includes('new-password-123'));
get('confirm-accept').events.click();await submission;await settle();
const saved=posts.findLast(p=>p.path==='/api/settings');
assert.equal(Object.keys(saved.body).length,10);assert.equal(saved.body.bandwidth,40);assert.equal(saved.body.router_password,'');
assert.equal(get('ap-password').value,'');assert.equal(window.RelayAdmin.pending(),true);assert.equal(get('settings-fields').disabled,true);
reject=true;await vm.runInContext('refresh()',context);assert.match(get('notice').textContent,/New hidden network/);
reject=false;next={...fixture,uptime_seconds:2};await vm.runInContext('refresh()',context);await settle();assert.equal(window.RelayAdmin.pending(),false);
get('admin-lock').events.click();assert.equal(window.RelayAdmin.unlocked(),false);assert.equal(get('settings-fields').disabled,true);
next={clients:[]};await vm.runInContext('refresh()',context);assert.equal(get('live-state').textContent,'Offline');
console.log('PASS: screen routing, locked/unlocked controls, dirty-form preservation, names, block/unblock, cancelled disconnect, settings validation/payload, restart/reconnect, filtering, offline recovery, safe text and pause.');
