const $ = selector => document.querySelector(selector);
const slides = [
  ['library-0','Library','Библиотека'],
  ['library-1','Mods','Моды'],
  ['advanced','Discover','Discover'],
  ['discover-grid','Modpacks','Сборки'],
  ['discover-versions','Pack versions','Версии сборки']
];
let index = 0;
const dialog = $('dialog');
function show(step=0) {
  index = (index + step + slides.length) % slides.length;
  const [file,en,ru] = slides[index];
  const title = document.documentElement.lang === 'ru' ? ru : en;
  $('#label').textContent = title;
  $('#count').textContent = '0'+(index+1)+' / 0'+slides.length;
  $('#screen').href = file+'.png';
  for(const image of document.querySelectorAll('main img')){
    image.src = file+'.png';
    image.alt = title+' — Phantom Launcher, Build 22';
  }
  if(step && !matchMedia('(prefers-reduced-motion: reduce)').matches)
    $('#screen img').animate({opacity:[.55,1]},220);
}
const translated = document.querySelectorAll('[data-ru],[data-label]');
translated.forEach(el=>el.dataset.en=el.dataset.label ? el.ariaLabel : el.textContent);
function language(lang){
  document.documentElement.lang = lang;
  document.title = 'Phantom Launcher — '+(lang==='ru'?'Лаунчер Minecraft':'Minecraft Launcher');
  translated.forEach(el=>{
    const text = lang==='ru' ? el.dataset.label || el.dataset.ru : el.dataset.en;
    if(el.dataset.label) el.setAttribute('aria-label', text);
    else el.textContent = text;
  });
  document.querySelectorAll('.lang button').forEach(b=>b.setAttribute('aria-pressed',b.lang===lang));
  show();
}
document.querySelectorAll('.lang button').forEach(b=>b.onclick=()=>{
  language(b.lang);
  try{localStorage.setItem('phantom-lang',b.lang)}catch{}
});
let lang='en';
try{if(localStorage.getItem('phantom-lang')==='ru') lang='ru'}catch{}
language(lang);
$('#prev').onclick=()=>show(-1);
$('#next').onclick=()=>show(1);
$('#screen').onclick=e=>{
  if(e.ctrlKey||e.metaKey||!dialog.showModal)return;
  e.preventDefault();
  dialog.showModal();
  dialog.scrollLeft=0;
};
dialog.onclick=e=>{if(e.target.tagName!=='IMG')dialog.close()};
$('#screenshots').onkeydown=e=>{
  if(e.key==='ArrowRight')show(1);
  if(e.key==='ArrowLeft')show(-1);
};
