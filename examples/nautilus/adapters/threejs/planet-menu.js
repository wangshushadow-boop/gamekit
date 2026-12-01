// 创建界面仅收集风格与 Seed，实际星球数据由 C++ 生成。
export function choosePlanet(){
    const panel=document.querySelector('#planet-menu'),seed=document.querySelector('#planet-seed');
    const random=()=>{seed.value=String(crypto.getRandomValues(new Uint32Array(1))[0]);};
    random();panel.hidden=false;
    document.querySelector('#reroll-seed').onclick=random;
    return new Promise(resolve=>{
        for(const button of panel.querySelectorAll('[data-style]'))button.onclick=()=>{
            const n=Number(seed.value);
            if(seed.value===''||!Number.isInteger(n)||n<0||n>0xffffffff){
                document.querySelector('#planet-error').textContent='请输入 0–4294967295 的整数 Seed。';return;
            }
            panel.hidden=true;resolve({style:Number(button.dataset.style),seed:n});
        };
    });
}
