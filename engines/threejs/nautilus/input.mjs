import {keyboardToken,parse} from '../common/input/bindings.mjs';

// 动作编号来自 Nautilus 协议。物理键仅由配置及玩家设置决定。
const press={interact:1,plant:2,dodge:18,primary_action:22,secondary_action:30,jump:28,
    quickslot_1:24,quickslot_2:25,quickslot_3:26,quickslot_4:27};
const release={primary_action:23,secondary_action:31,jump:4};
const continuous=['walk_forward','walk_back','steer_left','steer_right','sprint','crouch'];
const shortcuts=['inventory','home','shop','star_map','overview','surface_view','settings'];
const actions=[...Object.keys(press),...continuous,...shortcuts];

export function parseInput(text){
    const config=parse(text);
    if(config?.schema_version!==1||Object.keys(config).length!==2)throw Error('输入配置格式错误');
    const definitions=config.bindings;
    if(!definitions||Object.keys(definitions).length!==actions.length)throw Error('输入动作集合不匹配');
    for(const action of actions){
        const row=definitions[action];
        if(typeof row?.label!=='string'||!row.label.trim()||!Array.isArray(row.keys)||Object.keys(row).length!==2)
            throw Error('输入动作配置无效：'+action);
    }
    return definitions;
}

export function createControls(bindings,move,shortcut){
    return {
        down(source,repeat=false){
            const key=keyboardToken(source),action=bindings.action(key);
            if(!action)return false;
            if(repeat)return true;
            const held=bindings.pressed(action);
            bindings.down(key,source);
            if(!held){
                if(press[action])move(press[action]);
                else if(shortcuts.includes(action))shortcut(action);
            }
            return true;
        },
        up(source){
            // 两个键同时按住时，最后一个松开才结束蓄力。
            const action=bindings.up(source);
            if(release[action]&&!bindings.pressed(action))move(release[action]);
        }
    };
}
