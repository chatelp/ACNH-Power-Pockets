// ============================================================================
// ACNH Power Pockets - the style shared by the pages the console serves on the local
// network (Receive a list, Receive a design). A raw string literal, pasted into each
// page by the compiler: nothing is built at run time.
// ============================================================================
#pragma once

#define PP_PAGE_CSS R"CSS(@font-face{font-family:PP;src:url(/font.ttf) format("truetype");font-display:swap}
:root{--bg:#7AC143;--dot:#6FB739;--card:#F8F5EC;--ink:#5A4029;--ink2:#7A5C3E;--strong:#3B2A1A;--wood:#7A5C3E;--edge:#5C4430;--head:#F8F5EC;--sunk:#E6DCC3;--alt:#F1EBDD;--field:#FFFDF8;--btn:#3F7A2E;--btnink:#F8F5EC;--amber:#E8A33D;--okbg:#E3F1E0;--ok:#256B29;--errbg:#F9E1DD;--err:#A32F23;--link:#3F7A2E}
@media (prefers-color-scheme:dark){:root{--bg:#22301A;--dot:#2A3B20;--card:#2A1E12;--ink:#EADFC8;--ink2:#C2AE8C;--strong:#FBF6EA;--wood:#4A3726;--edge:#100B06;--sunk:#3A2B1D;--alt:#33251A;--field:#1E150D;--okbg:#1F3A1C;--ok:#A8DB97;--errbg:#47211B;--err:#F7ADA2;--link:#9BD36A}}
*{box-sizing:border-box}
[hidden]{display:none!important}
html{-webkit-text-size-adjust:100%}
body{margin:0;min-height:100vh;padding:20px 16px 28px;background:var(--bg) radial-gradient(var(--dot) 4px,transparent 4.6px) 0 0/32px 32px;color:var(--ink);font:17px/1.45 PP,ui-rounded,"Varela Round","Nunito",system-ui,sans-serif}
main{max-width:560px;margin:0 auto;background:var(--card);border:3px solid var(--edge);border-radius:16px;box-shadow:6px 6px 0 var(--edge);overflow:hidden}
header{display:flex;align-items:center;gap:14px;padding:14px 18px;background:var(--wood);color:var(--head)}
header img{width:56px;height:56px;border-radius:12px;flex:none}
h1{margin:0;font-size:22px;line-height:1.2;font-weight:400}
header p{margin:2px 0 0;font-size:15px;opacity:.85}
.in{padding:18px 18px 6px}
.lead{margin:0 0 6px}
ol{list-style:none;margin:0;padding:0}
ol>li{position:relative;padding:16px 0;border-top:2px dashed var(--sunk)}
ol>li:first-child{border-top:0}
ol>li::before{counter-increment:s;content:counter(s);position:absolute;left:0;top:14px;width:32px;height:32px;border-radius:50%;background:var(--amber);color:#3B2A1A;display:grid;place-items:center;font-size:17px}
ol{counter-reset:s}
h2{margin:4px 0 12px 44px;min-height:26px;font-size:18px;font-weight:400;color:var(--strong)}
.hint{margin:8px 0 0;font-size:14px;color:var(--ink2)}
input,button{font:inherit;color:inherit}
#code{display:block;width:100%;max-width:13rem;padding:8px 0 8px .6em;font-size:32px;letter-spacing:.6em;text-align:center;background:var(--field);border:2px solid var(--ink2);border-radius:10px;color:var(--strong);font-variant-numeric:tabular-nums}
#code::placeholder{color:var(--sunk);letter-spacing:.6em}
#link{width:100%;padding:11px 12px;background:var(--field);border:2px solid var(--ink2);border-radius:10px;font-size:16px;color:var(--strong)}
input:focus-visible,button:focus-visible,.zone:focus-within,a:focus-visible{outline:3px solid var(--amber);outline-offset:2px}
.zone{display:flex;flex-direction:column;align-items:center;gap:4px;padding:22px 14px;border:2px dashed var(--ink2);border-radius:12px;background:var(--alt);text-align:center;cursor:pointer}
.zone.over{border-style:solid;border-color:var(--btn);background:var(--okbg)}
.zone svg{width:34px;height:34px;color:var(--ink2)}
.zone b{font-weight:400;color:var(--strong)}
.zone span{font-size:14px;color:var(--ink2)}
.sr{position:absolute;width:1px;height:1px;overflow:hidden;clip:rect(0 0 0 0)}
.chip{display:flex;align-items:center;gap:10px;padding:10px 12px;border:2px solid var(--btn);border-radius:12px;background:var(--okbg);color:var(--ok)}
.chip div{flex:1;min-width:0}
.chip b{display:block;font-weight:400;overflow-wrap:anywhere;color:var(--strong)}
.chip span{font-size:14px}
.ghost{flex:none;padding:6px 10px;border:2px solid var(--ink2);border-radius:8px;background:transparent;cursor:pointer;font-size:15px}
.or{display:flex;align-items:center;gap:10px;margin:12px 0 8px;font-size:14px;color:var(--ink2)}
.or::before,.or::after{content:"";flex:1;border-top:2px solid var(--sunk)}
#send{width:100%;padding:14px;border:0;border-radius:12px;background:var(--btn);color:var(--btnink);font-size:19px;cursor:pointer;box-shadow:0 4px 0 #2B5620}
#send:active{transform:translateY(2px);box-shadow:0 2px 0 #2B5620}
#send:disabled{opacity:.6;cursor:wait}
#out{display:flex;gap:12px;align-items:flex-start;margin:4px 0 16px;padding:14px;border-radius:12px;border:2px solid}
#out[hidden]{display:none}
#out.ok{background:var(--okbg);color:var(--ok)}
#out.err{background:var(--errbg);color:var(--err)}
#out i{flex:none;width:28px;height:28px;border-radius:50%;display:grid;place-items:center;font-style:normal;font-size:17px;background:currentColor}
#out.ok i::after{content:"✓";color:var(--okbg)}
#out.err i::after{content:"!";color:var(--errbg)}
#out b{display:block;font-weight:400;font-size:18px}
#out p{margin:2px 0 0;overflow-wrap:anywhere}
.safe{display:flex;gap:10px;margin:0 0 18px;padding:12px 14px;border-radius:12px;background:var(--sunk);font-size:14px;line-height:1.4}
.safe svg{flex:none;width:22px;height:22px;margin-top:1px;color:var(--ink2)}
footer{max-width:560px;margin:18px auto 0;display:flex;align-items:center;gap:12px;padding:12px 14px;background:var(--card);border:3px solid var(--edge);border-radius:14px;font-size:15px}
footer img,.av{width:48px;height:48px;flex:none;border-radius:8px;image-rendering:pixelated}
.av{display:grid;place-items:center;background:var(--amber);color:#3B2A1A;font-size:22px}
footer p{margin:0}
footer small{display:block;font-size:13px;color:var(--ink2)}
a{color:var(--link);text-underline-offset:3px}
.gh{display:inline-flex;align-items:center;gap:6px}
.gh svg{width:16px;height:16px;fill:currentColor}
@media (min-width:600px){body{padding-top:40px}.in{padding:22px 26px 8px}header{padding:16px 26px}h1{font-size:26px}}
@media (prefers-reduced-motion:reduce){#send:active{transform:none}}
)CSS"
