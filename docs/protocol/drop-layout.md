# 掉落排列与合并

依据本地原版录像 `Garden`、`Ant-Hell-2`，冻结 build
`b7216fcfdce20df7d438dec9bec4a7284e66f6f3`。当前服务端通过当前版本的语义字段投影，
不复用历史 wire ID。[可复核证据](evidence/drop-layout.json)记录了录像哈希、帧序号、
实体句柄、原始实体片段和坐标；不包含鉴权帧。

录像中确认的行为：

- 5063 条经后继边界验证的完整掉落记录均为半径 35、地面图层 10。
- 同一批卡从相同坐标生成，再逐渐展开。Garden tick51941198 的两张卡最终水平间距
  149.898；tick51941532 的三张卡边长约129.77、外接圆半径约74.925。
- 展开顺序与怪物掉落表的成功项一致：Bee 的 Powder/Wing 对应右/左，
  Hornet 的 Missile/Pollen/Antennae 对应右/左下/左上。不是按稀有度排序。
- Ant-Hell-2 tick45678227 中，两个旧掉落分别飞向同种、同稀有度的新掉落；
  新掉落原句柄的 count 从1变2，旧卡的 collected 变1，坐标指向保留卡。
  tick45680987 的另一组对应合并前距离约139.81。合并可以发生在不同击杀之间。

实现先对每个花瓣独立执行 `基础倍率 × 用户 Bonus` 次掉落判定，包含未掉落和稀有度选择，
随后为每位领取者按花瓣种类和稀有度汇总成功项，直接生成带总数量的卡。
单堆留在中心，多堆按各组合首次成功的顺序等分半径75的圆，排列数量取汇总后的堆数，
不先生成逐份卡再等待合并。附近其他批次中同类同稀有度且 owner life 相同的卡，
仍可继续叠加到原生数量字段中。公共掉落与私有掉落不互并。
单堆数量超过 uint32 时拆为多个合法堆叠，实体容量按堆数而非成功 roll 数计算。

数量变化发送原生 loot_count 增量；被合并卡发送 collected 状态和目标坐标，
复用原客户端的飞行与收缩，最后删除。合并不调用库存入库；
真正拾取时才按合并后的总数提交一次。首次尝试入库后冻结该掉落的数量，
避免重试期间改变同一个持久 key 对应的库存数量。溢出 uint32 的两堆保持分离。

半径75及两张/三张排列有直接坐标证据。更多张数的等分圆属于同一规则的推广。
合并半径150、每0.5秒搜索、9/s指数展开速度是当前拟合值，尚未恢复原服务端常量；
保留哪张卡和合并后的寿命策略也属于本地选择。录像里批次中心还有少量共同漂移，
当前实现将圆心固定在死亡点。碰墙时使用地图移动约束。

复现与验证：

```sh
python3 -m tools.recording.audit.drop_layout --output docs/protocol/evidence/drop-layout.json
python3 -m unittest discover -s tests/recording -p 'drop_layout_test.py'
ctest --test-dir build/world/native --output-on-failure -R 'bonus|world_world_session|social_rewards'
```
