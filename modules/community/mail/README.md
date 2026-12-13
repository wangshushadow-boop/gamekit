# Mail 离线邮件

仅依赖 C++20 标准库。宿主可在玩家离线时登记投递，登录后按收件人查询 `inbox`。邮件正文和附件清单由宿主按邮件编号保存。下例模拟背包已满，腾出空间后重试，成功后再次领取会被拒绝。

```cpp
#include "gamekit/mail/mail.hpp"

bool claim_mail() {
    using namespace gamekit::mail;
    Mailbox mailbox;
    if (!mailbox.deliver(10, 7, true)) return false;
    int free_slots = 0;
    const auto grant = [&](MailId id, RecipientId recipient) {
        if (id != 10 || recipient != 7 || !free_slots) return false;
        --free_slots;
        return true;
    };
    if (mailbox.claim(10, 7, grant) != ClaimResult::failed) return false;
    free_slots = 2;
    return mailbox.claim(10, 7, grant) == ClaimResult::claimed
        && mailbox.claim(10, 7, grant) == ClaimResult::rejected && free_slots == 1;
}
```

同一实例串行调用。投递时传入非零邮件编号、非零收件人编号和是否带附件。宿主应一次性交付整封邮件的附件，并协调资产与邮件存档。见[跨实例恢复示例](demo/main.cpp)和[设计与限制](docs/design.md)。

## 独立接入

复制模块后用 `add_subdirectory` 加入工程并链接 `gamekit::mail`。在仓库根目录可运行以下命令。

```sh
cmake -S modules/community/mail -B build/isolated/mail -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/mail --config Release
ctest --test-dir build/isolated/mail -C Release --output-on-failure
build/isolated/mail/mail_demo
build/isolated/mail/mail_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准运行 100 轮，每轮投递 1,000 封邮件，各领取一次并拒绝一次重复领取，核对交付次数并输出每轮耗时的 P50、P95 和 P99，单位为毫秒。
