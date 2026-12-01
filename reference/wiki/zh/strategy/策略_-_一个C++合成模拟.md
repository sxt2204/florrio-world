---
title: "策略/一个C++合成模拟"
category: strategy
source_wiki: zh
source_url: "https://florrio.fandom.com/zh/wiki/策略/一个C++合成模拟"
page_id: 8021
source_bytes: 1961
last_edited: "2026-02-15T02:23:47Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
## C++计算

（来自哔哩哔哩up Debbbbbb的公会共同编写）

```
#include <iostream>
#include <map>

using namespace std;

double calculateProbability(int x, int n, int a) {
    if (x < 5 || n < 1) return 0.0;

    typedef map<int, map<int, double> > DPMap;
    DPMap dp_map;
    dp_map[x][0] = 1.0;
    double result = 0.0;

    for (int current_m = x; current_m >= 0; --current_m) {
        DPMap::iterator m_iter = dp_map.find(current_m);
        if (m_iter == dp_map.end()) continue;

        map<int, double> s_map = m_iter->second;
        dp_map.erase(m_iter);

        for (map<int, double>::iterator s_iter = s_map.begin(); s_iter != s_map.end(); ++s_iter) {
            int current_s = s_iter->first;
            double prob = s_iter->second;

            if (current_s >= n) {
                result += prob;
                continue;
            }

            if (current_m < 5) continue;

            int new_m_success = current_m - 5;
            int new_s_success = current_s + 1;
            double success_prob = prob * (a / 100.0);

            if (new_s_success >= n) {
                result += success_prob;
            } else {
                dp_map[new_m_success][new_s_success] += success_prob;
            }

            double failure_prob_total = prob * (1.0 - a / 100.0);
            for (int k = 1; k <= 4; ++k) {
                int new_m_failure = current_m - 5 + k;
                if (new_m_failure < 0) continue;
                double failure_prob = failure_prob_total * 0.25;
                dp_map[new_m_failure][current_s] += failure_prob;
            }
        }
    }

    return result;
}

int main() {
    int x, n, a;
    cout<<"输入 合成物品个数 至少合成个数 概率(无需输入%)" ;
    cin >> x >> n >> a;
    cout << calculateProbability(x, n, a) << endl;
    return 0;
}
```
