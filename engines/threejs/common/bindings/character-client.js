// 测试场景辅助层。所有角色业务操作直接调用统一 C ABI。
(function(root) {
    const check = code => { if (code !== 0) throw new Error('Character C API 错误码 ' + code); };
    class CharacterClient {
        static rowSize = 64;
        constructor(wasm) {
            this.wasm = wasm;
            this.context = wasm._character_create_context();
            if (!this.context) throw new Error('创建角色管理器失败');
            this.idsPtr = 0;
            this.rowsPtr = 0;
            this.count = 0;
        }
        text(value, action) {
            const bytes = new TextEncoder().encode(value + '\0');
            const p = this.wasm._malloc(bytes.length);
            if (!p) throw new Error('WASM 内存分配失败');
            try {
                this.wasm.HEAPU8.set(bytes,p);
                return action(p);
            } finally { this.wasm._free(p); }
        }
        loadTemplate(path) {
            this.text(path,p => check(this.wasm._character_load_template(this.context,p)));
        }
        createScene(count) {
            // 数量限制只属于网页 Demo，不是 C API 的限制。
            if (![100,1000,10000].includes(count) || this.count !== 0) throw new Error('无效场景数量');
            if (this.wasm._demo_character_get_snapshot_stride() !== CharacterClient.rowSize) throw new Error('快照 ABI 不匹配');
            this.loadTemplate('/templates/example.yaml');
            this.loadTemplate('/templates/archer.yaml');
            this.idsPtr = this.wasm._malloc(count * 8);
            this.rowsPtr = this.wasm._malloc(count * CharacterClient.rowSize);
            if (!this.idsPtr || !this.rowsPtr) throw new Error('WASM 内存分配失败');
            const ids = new DataView(this.wasm.HEAPU8.buffer,this.idsPtr,count*8);
            for (let i=0;i<count;i++) ids.setBigUint64(i*8,BigInt(i+1),true);
            const half = Math.ceil(count / 2);
            this.text('infantry_basic',p => check(this.wasm._character_create_batch(this.context,this.idsPtr,half,p,0)));
            this.text('archer_basic',p => check(this.wasm._character_create_batch(this.context,this.idsPtr+half*8,count-half,p,0)));
            this.count = Number(this.wasm._character_get_count(this.context));
            if (this.count !== count) throw new Error('角色数量不一致');
        }
        id(row) {
            // 64 位 ID 不转换为 Number 或 float。
            return new DataView(this.wasm.HEAPU8.buffer).getBigUint64(this.idsPtr+row*8,true);
        }
        read() {
            check(this.wasm._demo_character_get_snapshots(this.context,this.idsPtr,this.count,this.rowsPtr));
            // 每次重新获取堆视图并复制，WASM 内存增长不会使快照失效。
            return new DataView(this.wasm.HEAPU8.slice(this.rowsPtr,this.rowsPtr+this.count*CharacterClient.rowSize).buffer);
        }
        health(row,delta) { return this.wasm._demo_character_apply_health_delta(this.context,this.id(row),delta,0); }
        modifier(row,enabled) {
            return this.text('demo_sword',p => enabled
                ? this.wasm._demo_character_boost(this.context,this.id(row),p,8)
                : this.wasm._character_remove_modifiers(this.context,this.id(row),p));
        }
        dispose() {
            if (this.idsPtr) this.wasm._free(this.idsPtr);
            if (this.rowsPtr) this.wasm._free(this.rowsPtr);
            if (this.context) this.wasm._character_destroy_context(this.context);
            this.idsPtr = this.rowsPtr = this.context = this.count = 0;
        }
    }
    root.CharacterClient = CharacterClient;
    if (typeof module !== 'undefined' && module.exports) module.exports = CharacterClient;
})(globalThis);
