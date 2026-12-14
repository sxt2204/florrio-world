# 花瓣与伤害修复依据

本次按当前玩法修正 Orange：防御仍有接触伤害，且三个部分均进入普通花瓣吸引逻辑。
`reference/wiki/en/petals/Orange.md` 的防御不交互描述与本次确认的行为冲突，不能再作为
禁用防御接触的依据；同步更新 raw behavior 的描述并重新生成运行时数据。

Shell 与 Rose、Dahlia 共用追向受益者的惯性弹簧和线段扫掠接触判断。固定 300 单位/秒
追赶会使 Shell 无法追上持续移动的花朵，而单看积分终点又会漏掉穿过花朵的接触。
Shell、Cotton、Sponge 攻击时保留中立目标半径，防御仍正常收缩。

Shovel 的原件导出 `activationTime=2000` 对应遁地持续两秒，不再作为使用前的等待。
真实 reload 完成后，已有 defend 输入应在同一 tick 遁地；地面 Uranium 的部署仍先于
遁地提交，确保装备槽顺序不会改变结果。

Claw 的数值直接使用 `reference/52618cae/exports/petals.jsonl` 的 `ExtraDamage`，
由 `data/catalog/catalog.json` 提供稀有度对应值。原件英文描述要求目标生命值高于 80%，
每次接触交换重新检查当前生命值。英文 `reference/wiki/en/petals/Claw.md:36` 明确
额外部分不随花瓣耐久降低；该页第 86、90 行策略中的 “bypass” 不能证明额外伤害
免疫护甲扣减，因此不据此添加免护甲特例，合并后的物理伤害按通用规则扣除护甲
（`reference/wiki/en/mechanics/Armor.md:16`）。花朵、Mecha Flower 和 Gambler 的伤害
减半，补充规则见该 Claw 页第 119 行。额外部分与普通伤害一同进入护盾和伤害共享，
且不会因共享再次触发 Claw 加成。

Fly 的物理 Miss 仅把接触伤害降为零，继续施加该接触携带的毒和独立电伤害；原有毒
tick 与电伤害均不执行物理闪避。依据当前英文 `mobs/Fly.md#Evasion`。

回归覆盖移动中吃 Shell、攻击半径、Orange 防御吸引和伤害、Shovel 冷却边沿、Fly
100% 物理闪避下的各伤害通道，以及 Claw 的逐击阈值、护甲、耐久和稀有度。
