// 纯 UI 矢量符号，不创建第二套美术资源库。
const shapes={
    bow:'<path d="M4 2Q24 12 4 22L12 12Z" fill="none" stroke="currentColor" stroke-width="2"/><path d="M4 2V22" stroke="currentColor"/>',
    star:'<path fill="currentColor" d="m12 1 3.3 6.7 7.4 1.1-5.4 5.2 1.3 7.4-6.6-3.5-6.6 3.5 1.3-7.4L1.3 8.8l7.4-1.1Z"/>',
    food:'<path fill="currentColor" d="M12 7C5 1 0 8 3 16c2 6 5 8 9 5 4 3 7 1 9-5 3-8-2-15-9-9Z"/><path d="M12 7q-1-6 4-6" stroke="currentColor" stroke-width="2" fill="none"/><path fill="currentColor" d="M13 5q2-6 8-3-2 5-8 3Z"/>',
    tool_filter:'<path fill="currentColor" d="m2 22 11-13 3 3L5 24zM5 3q10-4 18 7l-2 4-7-7-8-1z"/>',
    more:'<g fill="currentColor"><circle cx="4.5" cy="12" r="2.5"/><circle cx="12" cy="12" r="2.5"/><circle cx="19.5" cy="12" r="2.5"/></g>',
    health:'<path fill="#176841" d="M12 21S2 15 2 8a5.5 5.5 0 0 1 10-3 5.5 5.5 0 0 1 10 3c0 7-10 13-10 13Z"/>',
    stamina:'<path fill="#176841" d="m14 1-11 13h7l-1 9 12-14h-8z"/>',
    attack:'<path fill="currentColor" d="m18 2 4 0v4L11 17l2 2-2 2-3-3-4 4-2-2 4-4-3-3 2-2 2 2z"/>',
    defense:'<path fill="currentColor" d="M12 2 21 5v7c0 5-4 8-9 10-5-2-9-5-9-10V5Zm0 4v12c4-2 5-4 5-7V8Z"/>',
    speed:'<path fill="currentColor" d="M22 3C12 1 4 6 5 14l-3 6 3 1 4-6c6 1 12-4 13-12Z"/><path d="m7 16 8-8" stroke="#fff5e3" stroke-width="1.3" stroke-linecap="round"/>',
    bag:'<path fill="currentColor" d="M8 3h8l2 4h2l2 15H2L4 7h2zM9 5 8 8h8l-1-3Z"/><rect x="7" y="12" width="10" height="7" rx="2" fill="#fff5e3"/>',
    coin:'<circle cx="12" cy="12" r="10" fill="#e9b432" stroke="#c18a24"/><circle cx="12" cy="12" r="7" fill="#f8d56a" stroke="#ce992d"/><path d="M14.5 7.5h-4a2.3 2.3 0 0 0 0 4.5h3a2.3 2.3 0 0 1 0 4.5H9m3-11v13" stroke="#b27b17" stroke-width="1.5" fill="none"/>',
    berry:'<path d="M12 10Q8 3 15 2M12 9q5-8 10-4" stroke="#4e9146" stroke-width="2.3" fill="none"/><circle cx="7.5" cy="14" r="5.6" fill="#c94637"/><circle cx="16.5" cy="14" r="5.6" fill="#ed6550"/><circle cx="12" cy="18" r="4.8" fill="#b6302b"/><circle cx="6" cy="12" r="1.4" fill="#ffb39b"/>',
    seed:'<g fill="#d6a549" stroke="#b58130"><ellipse cx="7" cy="6" rx="3" ry="4.8" transform="rotate(35 7 6)"/><ellipse cx="16" cy="11" rx="3.4" ry="5" transform="rotate(35 16 11)"/><ellipse cx="8" cy="18" rx="3" ry="4.5" transform="rotate(35 8 18)"/></g>',
    friendship:'<path d="M12 11V3m0 8C1 11 2 2 12 7m0 4c11 0 10-9 0-4m0 4v11" fill="#54a36b" stroke="#3c8654" stroke-width="1.7"/>',
    wood:'<path d="m3 14 11-11 7 4 1 5-11 10z" fill="#a97140"/><path d="m7 14 11-10 3 3L10 18" fill="#c98c4d"/><ellipse cx="7" cy="17.5" rx="6" ry="4.8" transform="rotate(44 7 17.5)" fill="#e7bd73" stroke="#a97140"/><path d="m4 16 6 5" stroke="#c29150" stroke-width="1.4"/>',
    stone:'<path d="M2 15 5 7 13 3l8 6 2 8-9 5-10-3Z" fill="#7e888c"/><path d="m5 7 8-4 8 6-8 4-8-6" fill="#aab1af"/><path d="m13 13 8-4 2 8-9 5z" fill="#656e73"/>',
    tool:'<path d="m3 22 12-15 3 2L6 24z" fill="#a8703d"/><path d="M4 4q10-7 19 6l-5 4-6-6-7 1z" fill="#88918d" stroke="#59645f"/>',
    steel:'<path d="m3 22 12-15 3 2L6 24z" fill="#98673d"/><path d="M4 4q10-7 19 6l-5 4-6-6-7 1z" fill="#c0d0d8" stroke="#748b9a"/>',
    bench:'<path d="M3 4h18v7H3zM2 13h20v4H2zm3 4h3v5H5zm11 0h3v5h-3z" fill="#b58550"/>',
    cabin:'<path d="m1 10 11-9 11 9z" fill="#ad694e"/><path d="M4 10h16v12H4z" fill="#d9bd8b"/><path d="M10 14h5v8h-5z" fill="#806344"/>',
    grid:'<g fill="currentColor"><rect x="2" y="2" width="9" height="9" rx="2"/><rect x="13" y="2" width="9" height="9" rx="2"/><rect x="2" y="13" width="9" height="9" rx="2"/><rect x="13" y="13" width="9" height="9" rx="2"/></g>',
    head:'<path d="M3 15V11a9 9 0 0 1 18 0v4h-5v-3H8v3zM2 16h20v3H2z" fill="currentColor"/>',
    chest:'<path d="m8 2 4 3 4-3 7 5-4 6-3-2v11H8V11l-3 2-4-6z" fill="currentColor"/>',
    legs:'<path d="M5 2h14l1 20h-7l-1-11-1 11H4Z" fill="currentColor"/>',
    feet:'<path d="M3 2h7v12l3 4v4H1v-7l2-4zm12 0h7v12l2 4v4H14v-7l1-4z" fill="currentColor"/>',
    ring:'<circle cx="12" cy="15" r="7" fill="none" stroke="currentColor" stroke-width="3"/><path d="m7 3 5-3 5 3-5 5z" fill="currentColor"/>',
    hand:'<path fill="currentColor" d="m5 12 1-8q1-2 2 0v6-8q2-2 3 0v8-9q2-2 3 0v10l2-7q2-2 3 0l-1 10 4-3q2 1 1 3l-5 8H8l-6-9q0-3 3-1z"/>',
    resource:'<g fill="currentColor"><path d="m12 1 6 3v6l-6 3-6-3V4zM6 12l5 3v6l-5 3-5-3v-6zM18 12l5 3v6l-5 3-5-3v-6z"/></g>',
    person:'<circle cx="12" cy="6" r="5" fill="currentColor"/><path d="M2 23v-5a10 10 0 0 1 20 0v5z" fill="currentColor"/>',
    close:'<path d="m6 6 12 12M18 6 6 18" stroke="currentColor" stroke-width="2.8" fill="none" stroke-linecap="round"/>'
};
export function icon(name){
    const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');
    svg.setAttribute('viewBox','0 0 24 24');svg.setAttribute('aria-hidden','true');
    svg.classList.add('ui-icon');svg.innerHTML=shapes[name]||shapes.resource;
    return svg;
}
const itemIcons={nautilus_berry:'berry',nautilus_seed:'seed',nautilus_wood:'wood',nautilus_stone:'stone',
    nautilus_tool:'tool',nautilus_steel_tool:'steel',nautilus_bench:'bench',nautilus_cabin:'cabin',
    nautilus_sword:'attack',nautilus_axe:'tool_filter',nautilus_bow:'bow',nautilus_shield:'defense',nautilus_helmet:'head',
    nautilus_chest:'chest',nautilus_leggings:'legs',nautilus_boots:'feet',nautilus_ring:'ring',nautilus_leather_vest:'chest'};
export const itemIcon=item=>icon(itemIcons[item.definition_id]||'resource');
