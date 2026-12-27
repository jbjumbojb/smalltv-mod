// Bitcoin's own tab and its settings payload, exercised against webui.html.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const vm=require('node:vm');
const html=fs.readFileSync(process.env.WEBUI_HTML||'src/webui.html','utf8');
const between=(a,b)=>{const i=html.indexOf(a),k=html.indexOf(b,i);assert.ok(i>=0&&k>i,'page text not found: '+a);return html.slice(i,k)};

assert.match(html,/<button data-t="bitcoin">Bitcoin<\/button>/);
assert.match(html,/<option value="bitcoin">Bitcoin blockclock<\/option>/);
assert.match(html,/<input id="carouselBitcoin" type="checkbox">/);
assert.match(html,/bitcoin:'carouselBitcoin'/);
assert.match(html,/\['ticker','bitcoin','usage','radar','rain','calendar','ha'\]\.forEach/);
assert.match(html,/if\(\$\('bitcoin'\)\)o\.bitcoin=/);
assert.match(html,/sc\('carouselBitcoin',c\.carouselBitcoin===true\)/);
assert.match(html,/function btcFeedLine\(f\)/);
assert.match(html,/satoshi-quote\.pages\.dev/);
assert.match(html,/local date and time using the timezone in Display/);
assert.match(html,/C\.mode==='bitcoin'/);

const helpers=between('function $(id)','// sun begin');
const feat=between('var MODEOPT=','function modeChanged()');
const collectCode=between('function collect(){','function saveAll(){');
const els={};
function add(id,value,checked){els[id]={id,value:value==null?'':String(value),checked:!!checked,textContent:'',innerHTML:'',style:{}}}
add('mode','bitcoin');add('carouselSec',45);add('brightness',80);add('rotation',0);
add('hostname','smalltv-test');add('apSsid','SmallTV-Test');
add('carouselBitcoin',undefined,true);add('bitcoin');
add('btcCurrency','USD');add('btcRotateSec',12);add('btcPollSec',90);add('btcShowQuote',undefined,true);
const document={getElementById:id=>els[id]||null,querySelectorAll:()=>[]};
const ctx={document,C:{},parseInt,parseFloat,Object,collectWifi:()=>[],toast:()=>{}};
vm.createContext(ctx);
vm.runInContext(helpers+feat+collectCode,ctx);
const out=ctx.collect();
assert.equal(out.mode,'bitcoin');
assert.equal(out.carouselBitcoin,true);
assert.deepEqual({...out.bitcoin},{currency:'USD',rotateSec:12,pollSec:90,showQuote:true});

// The same page serializes THB and a hidden quote page without dropping the
// rest of the settings payload.
els.btcCurrency.value='THB';els.btcShowQuote.checked=false;
const thb=ctx.collect();
assert.deepEqual({...thb.bitcoin},{currency:'THB',rotateSec:12,pollSec:90,showQuote:false});
assert.equal(thb.hostname,'smalltv-test');

console.log('bitcoin web UI tests passed');
