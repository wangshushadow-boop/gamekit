// 业务层固定步长；与渲染帧无关。时间使用毫秒，模拟回调使用秒。
export class SimulationClock {
    constructor(stepMs=20,maxSteps=10){
        this.stepMs=stepMs;this.maxSteps=maxSteps;this.previous=null;this.accumulator=0;
    }
    reset(now){this.previous=now;this.accumulator=0;}
    advance(now,step){
        if(this.previous===null){this.reset(now);return 0;}
        const elapsed=Math.max(0,now-this.previous);this.previous=now;
        // 最多追赶 200ms；长时间挂起时丢弃超额积压，避免死亡螺旋。
        this.accumulator=Math.min(this.accumulator+elapsed,this.stepMs*this.maxSteps);
        let steps=0;
        while(this.accumulator>=this.stepMs&&steps<this.maxSteps){
            step(this.stepMs/1000);this.accumulator-=this.stepMs;steps++;
        }
        return steps;
    }
}
