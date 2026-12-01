import {advance, angular, origin, place, toward, turn} from './sphere.js';

export class Island {
    constructor(config, combat, rule, kit) {
        this.config=config;
        this.combat=combat;
        this.rule=rule;
        this.kit=kit;
        this.player={...origin(),id:kit.create('player')};
        this.friendship=0;
        this.swing=0;
        this.height=0;
        this.verticalSpeed=0;
        this.stance='walk';
        this.message='前方的红果熟了，靠近后按 E 采摘。';
        this.bushes=[{p:place(0,-1.7,config.radius).p, ready:0}];
        this.rock=place(4,-9,config.radius).p;
        this.home=place(-3,-2,config.radius).p;
        this.animals=[['rabbit',1,-3],['beast',4,-6],['beast',7,-8]].map(([kind,x,z])=>{
            const pose=place(x,z,config.radius);
            return {...pose,kind,nest:pose.p,nestFacing:pose.f,id:kit.create(kind),mode:'idle',timer:0};
        });
    }
    get berries(){return this.kit.berries();}
    get playerHealth(){return this.kit.snapshot(this.player.id).hp;}
    distance(a,b) {return angular(a,b)*this.config.radius;}

    interact() {
        const rabbit=this.animals[0];
        if(this.berries && rabbit.mode!=='rest' && this.distance(this.player.p,rabbit.p)<this.config.reach){
            if(!this.kit.takeBerry())return;
            this.friendship++;
            return this.message='绒耳兔吃掉了浆果，向你靠近了一点。';
        }
        const bush=this.bushes.find(b=>!b.ready && this.distance(this.player.p,b.p)<this.config.reach);
        if(!bush)return this.message='附近没有成熟的浆果。';
        if(!this.kit.addBerry())return this.message='背包已满。';
        bush.ready=this.config.regrow;
        this.message='采到一颗浆果。靠近兔子喂食，或换个地方种下。';
    }
    plant() {
        if(!this.berries)return this.message='先采一颗浆果。';
        if(this.bushes.some(b=>this.distance(this.player.p,b.p)<1.3))return this.message='离其他果丛再远一点。';
        if(!this.kit.takeBerry())return;
        this.bushes.push({p:[...this.player.p],ready:this.config.regrow});
        this.message='已种下浆果，稍后会结果。';
    }
    // 组合层负责筛选对象和生命变化；命中、减伤与边界夹紧交给 Combat。
    hit(from,to) {
        const source=this.kit.snapshot(from.id),target=this.kit.snapshot(to.id);
        if(!source.alive||!target.alive)return false;
        const dist=this.distance(from.p,to.p);
        // 壳角兽沿地面冲撞；越过碰撞高度可以躲开，正面举防才会格挡。
        if(to===this.player && this.height>this.config.charge_height)return false;
        const blocking=to===this.player && this.stance==='guard' &&
            (dist<.001 || angular(to.f,toward(to.p,from.p))<=Math.PI/2);
        const angle=dist<0.001?0:angular(from.f,toward(from.p,to.p))*180/Math.PI;
        const heightDifference=from===this.player || to===this.player ? this.height : 0;
        const result=this.combat.resolve(this.rule,{
            hit:{mode:0,distance_m:Math.hypot(dist,heightDifference),angle_deg:angle,hit_roll:Math.random()},
            damage:{attack:source.attack,critical_roll:Math.random()},
            defense:{defense:target.defense,resistance:0,block_rate:blocking?1:0,block_damage_multiplier:this.config.guard_damage_factor,block_roll:0}
        });
        if(!result.hit)return false;
        const effect=this.combat.effect(target.hp,target.max_health,-result.final_damage);
        const after=this.kit.health(to.id,effect.applied_delta);
        if(!after.alive){
            if(to===this.player){
                this.kit.destroy('player',to.id);
                Object.assign(to,origin(),{id:this.kit.create('player')});
                this.height=0; this.verticalSpeed=0; this.swing=0; this.stance='walk';
                this.message='你在家门口醒来了。';
            }else{
                Object.assign(to,{p:to.nest,mode:'rest',timer:this.config.rest});
                this.message='小动物回窝休养了。';
            }
        }else if(to===this.player){
            this.message=result.blocked?'挡住了正面冲撞，受到的伤害降低。':'被冲撞了！转向侧面避开下一击。';
        }else if(to.kind==='rabbit'){
            to.f=toward(to.p,from.p).map(x=>-x);
            to.mode='flee'; to.timer=1.2; this.message='绒耳兔受惊跑开了。';
        }else{
            this.prepare(to,from);
            this.message='壳角兽开始刨地，快躲开！';
        }
        return true;
    }
    prepare(beast,target) {
        if(this.distance(beast.p,target.p)>.001)beast.f=toward(beast.p,target.p);
        beast.target=target; beast.mode='windup'; beast.timer=this.config.windup;
    }
    attack() {
        if(this.swing>0 || this.stance==='guard')return;
        this.swing=this.config.tool_windup+this.config.tool_recovery;
        this.message='举起工具……';
    }
    strike() {
        const targets=this.animals.filter(a=>a.mode!=='rest').sort((a,b)=>this.distance(this.player.p,a.p)-this.distance(this.player.p,b.p));
        this.message='挥了一下，目标不在前方近处。';
        targets.some(a=>this.hit(this.player,a));
    }
    jump() {
        if(this.height>0 || this.verticalSpeed>0 || this.stance==='guard' || this.stance==='crouch')return;
        this.verticalSpeed=this.config.jump_speed;
    }
    tick(dt,walk,steer,input={}) {
        const c=this.config;
        // 高度沿当地地表法线计算；只有落地后才能再次起跳。
        if(this.verticalSpeed || this.height){
            this.height=Math.max(0,this.height+this.verticalSpeed*dt-.5*c.gravity*dt*dt);
            this.verticalSpeed=this.height>0?this.verticalSpeed-c.gravity*dt:0;
        }
        let speed=this.kit.snapshot(this.player.id).speed;
        this.stance='walk';
        if(!this.height && input.guard && !this.swing){
            this.stance='guard'; speed=c.crouch_speed;
        }else if(!this.height && input.crouch){
            this.stance='crouch'; speed=c.crouch_speed;
        }else if(input.sprint && walk>0 && !this.swing){
            this.stance='sprint'; speed=c.sprint_speed;
        }
        turn(this.player,steer*c.turn_speed*dt);
        if(walk){
            const next={...this.player};
            advance(next,walk*speed*dt/c.radius);
            if(this.distance(next.p,this.home)>1.55 && this.distance(next.p,this.rock)>1.15)
                Object.assign(this.player,next);
        }
        // 在前摇结束的模拟步重新取双方位置，目标可以走出攻击范围。
        const before=this.swing;
        this.swing=Math.max(0,before-dt);
        if(before>c.tool_recovery && this.swing<=c.tool_recovery)this.strike();
        for(const bush of this.bushes)bush.ready=Math.max(0,bush.ready-dt);
        for(const a of this.animals)this.updateAnimal(a,dt);
    }
    updateAnimal(a,dt) {
        const c=this.config;
        a.timer=Math.max(0,a.timer-dt);
        if(a.mode==='idle'){
            // 兔子循果丛觅食；两只壳角兽靠近同一片食场后会争食。
            let goal=this.animals[1].nest;
            if(a.kind==='rabbit'){
                const ripe=this.bushes.filter(b=>!b.ready);
                const nearest=ripe.reduce((best,b)=>this.distance(a.p,b.p)<this.distance(a.p,best)?b.p:best,ripe[0]?.p??a.nest);
                goal=this.friendship && this.distance(a.p,this.player.p)<4 ? this.player.p : nearest;
            }
            if(this.distance(a.p,goal)>1){
                a.f=toward(a.p,goal);
                advance(a,dt*this.kit.snapshot(a.id).speed/c.radius);
            }
            if(a.kind==='beast'){
                const rival=this.animals.find(b=>b!==a && b.kind==='beast' && b.mode==='idle' && this.distance(a.p,b.p)<2.2);
                if(rival)this.prepare(a,rival);
            }
            return;
        }
        if(a.mode==='windup' && !a.timer){a.mode='charge';a.timer=.8;}
        if(a.mode==='charge'){
            if(this.distance(a.p,this.rock)<1){a.mode='stunned';a.timer=2;return;}
            if(a.target.mode!=='rest' && this.distance(a.p,a.target.p)<1.35 && this.hit(a,a.target)){
                a.mode='recover';a.timer=1;return;
            }
            advance(a,dt*c.charge_speed/c.radius);
        }
        if(a.mode==='flee')advance(a,dt*3/c.radius);
        if(!a.timer){
            if(a.mode==='rest'){
                this.kit.destroy(a.kind,a.id);
                Object.assign(a,{id:this.kit.create(a.kind),p:a.nest,f:a.nestFacing});
            }
            a.mode='idle';
        }
    }
}
