#pragma once
// 单层时间轮：每格1秒，超过一圈的任务用 rounds 记录圈数
#include <array>
#include <functional>
#include <list>
#include <unordered_map>
#include <vector>

class TimeWheel {
public:
    using Task = std::function<void()>;

    void add(long long key, long long delaySec, Task task) {
        cancel(key);
        if (delaySec < 1) delaySec = 1;
        const int slot = int((m_cur + delaySec) % Slots);
        m_slots[slot].push_front({key, (delaySec - 1) / Slots, std::move(task)});
        m_index[key] = {slot, m_slots[slot].begin()};
    }

    void cancel(long long key) {
        auto it = m_index.find(key);
        if (it == m_index.end()) return;
        m_slots[it->second.first].erase(it->second.second);
        m_index.erase(it);
    }

    void tick() {
        m_cur = (m_cur + 1) % Slots;
        std::vector<Task> due;
        auto &list = m_slots[m_cur];
        for (auto it = list.begin(); it != list.end();) {
            if (it->rounds > 0) { --it->rounds; ++it; continue; }
            due.push_back(std::move(it->task));
            m_index.erase(it->key);
            it = list.erase(it);
        }
        for (auto &t : due) t();   // 遍历结束后再执行，任务内可安全增删
    }

private:
    static constexpr int Slots = 60;
    struct Node { long long key; long long rounds; Task task; };
    std::array<std::list<Node>, Slots> m_slots;
    std::unordered_map<long long, std::pair<int, std::list<Node>::iterator>> m_index;
    int m_cur = 0;
};
