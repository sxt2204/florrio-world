---
title: "策略/数学方法/DPS计算"
category: strategy
source_wiki: zh
source_url: "https://florrio.fandom.com/zh/wiki/策略/数学方法/DPS计算"
page_id: 4635
source_bytes: 5826
last_edited: "2026-02-14T09:31:38Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
## 免责声明

我是云玩家，不知道。 --6361<br> 发现错误请勿直接修改，可以在讨论区补充。<br> 本页面所有内容均为理论数值，但少部分内容非完全严格按照期望值计算（chip只有估算值，talisman浮动忽略）。

## 参数说明（~~报菜名~~）

- a m {\displaystyle a_m} ![{\displaystyle a_{m}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/f23181e033727033a65f4975935d2664e3175fcc)=生物护甲
- a p {\displaystyle a_p} ![{\displaystyle a_{p}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/6034c05847a692bff037a0f748eddd08b9d1bac3)=花瓣护甲
- a f {\displaystyle a_f} ![{\displaystyle a_{f}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/1fc1724b4604a06fc77506f885e88f84b84f3e8b)=花朵护甲
- d m {\displaystyle d_m} ![{\displaystyle d_{m}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/d2662881d4a7705255286d35f080a615fd37a976)=生物伤害
- d p {\displaystyle d_p} ![{\displaystyle d_{p}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/771600d64ccc1fd77b254b0d260aed6947dc3d7c)=花瓣伤害
- d f {\displaystyle d_f} ![{\displaystyle d_{f}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/db7bbb7089b6caf3d30baba00da026557093c12d)=花朵伤害
- h m {\displaystyle h_{m}} ![{\displaystyle h_{m}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/837e87819605b897c6f06d76253be11d32bd9876)=生物血量
- h p {\displaystyle h_p} ![{\displaystyle h_{p}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/a2ff668ae6c1e68bfc9c13a63d9f02f69d0c62b9)=花瓣血量
- h f {\displaystyle h_{f}} ![{\displaystyle h_{f}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/3df377fa213e2b169f87480167ff68531aba1a2b)=花朵血量（用海星自动75%）
- r f {\displaystyle r_f} ![{\displaystyle r_{f}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/cce8d61ae37f7aff0f6e28bb9224af32582dce7f)=花朵每秒治疗
- t p {\displaystyle t_p } ![{\displaystyle t_{p}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/5aa781b9662b4d246c447aadfdf5527059ec1e95)=花瓣冷却时间
- m p {\displaystyle m_p } ![{\displaystyle m_{p}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/6eef73b65e7e82af2d077f30bf836d07c6433f22)=单个花瓣粒子数量
- r p {\displaystyle r_p} ![{\displaystyle r_{p}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/2242fe0fbdc26be8ecf11c4562b4cf591b0c93d8)=花瓣旋转速度
- i {\displaystyle i} ![{\displaystyle i}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/b2a0ddcf087b2edf272a5f29392de7db217709a4)=伤害间隔=0.04s（仅考虑适用花瓣）
- c p {\displaystyle c_p } ![{\displaystyle c_{p}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/9883d98af8464330863a52a3250f8a95cfb1cea1)=花瓣打击次数= ⌈ ⌈ h p d m − − a p ⌉ ⌉ {\displaystyle \lceil {\frac {h_{p}}{d_{m}-a_{p}}}\rceil } ![{\displaystyle \lceil {\frac {h_{p}}{d_{m}-a_{p}}}\rceil }](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/3bc7a4e44acf2d9a9f0122eadb3af828aeea8fdc)（部分花瓣如[电池](电池)=3，[闪电](闪电)=1等有特别标注）
- c m {\displaystyle c_m} ![{\displaystyle c_{m}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/1cc33f35493b0e573b9822f15f430d75e682b350)=最高单次连击生物次数（受距离，转速，生物等因素影响，你可以尝试根据不同场景将其取为不同的值，比如5）
- d r {\displaystyle d_r} ![{\displaystyle d_{r}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/e9dc2d074fc09ca897a229e02357889d32f51abd)=实际期望伤害= m a x { d p − − a m , 0 } {\displaystyle max\{d_{p}-a_{m},0\}} ![{\displaystyle max\{d_{p}-a_{m},0\}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/50364446546cb2115424c07bc9319709d925a6bf)（换成玩家伤害也是一样的，电伤直接取花瓣伤害，毒伤下文中单独计算）
- **对于[骰子](骰子)，l为幸运值，应取实际期望伤害**= 95 − − 4 ∗ ∗ l 100 ∗ ∗ max { d p − − a m , 0 } + 5 + 4 ∗ ∗ l 100 ∗ ∗ max { 35 ∗ ∗ d p − − a m , 0 } {\displaystyle {\frac {95-4*l}{100}}*\max\{d_{p}-a_{m},0\}+{\frac {5+4*l}{100}}*\max\{35*d_{p}-a_{m},0\}} ![{\displaystyle {\frac {95-4*l}{100}}*\max\{d_{p}-a_{m},0\}+{\frac {5+4*l}{100}}*\max\{35*d_{p}-a_{m},0\}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/73b8bcbaec18685b2cc5f48a980c0882d77d4f3c)
- t c {\displaystyle t_c } ![{\displaystyle t_{c}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/506885ccca4b4a3dfe59b4a6386a105ee973a484)=旋转一圈（或者再次命中生物的时间间隔，在绕圈打overmind/计算如电池之类的特殊花瓣时可能用到这种计算）所需的总时间
- t r {\displaystyle t_r} ![{\displaystyle t_{r}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/c4f46cd0cfe808f5edfa404614f6994181915f7b)=花瓣进入冷却至命中生物所需的总时间（大部分情况可以取成冷却时间+0.08或+0.1，部分特殊花瓣可能加上额外冷却或直接取为花瓣冷却）
- f c {\displaystyle f_c} ![{\displaystyle f_{c}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/84ce7b8562db3d97ccf9bd5614e6253799ad6ef3)=旋转一圈（同上）所需的总帧数= ⌈ ⌈ t c i ⌉ ⌉ {\displaystyle \lceil {\frac {t_{c}}{i}}\rceil } ![{\displaystyle \lceil {\frac {t_{c}}{i}}\rceil }](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/18d53302db43e55de7df20cc619a4318cf649f5c)
- f r {\displaystyle f_{r}} ![{\displaystyle f_{r}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/989302fba1fa408abd94f97285cdff0f501de525)=花瓣进入冷却至命中生物所需的总帧数= ⌈ ⌈ t r i ⌉ ⌉ {\displaystyle \lceil {\frac {t_{r}}{i}}\rceil } ![{\displaystyle \lceil {\frac {t_{r}}{i}}\rceil }](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/6c174cbb45c99529b33012f0747896d3be30c43d)

## 大部分花瓣适用的dps计算

- p {\displaystyle p} ![{\displaystyle p}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/dfcc36072e184473b3af68b0ce24a77b4ebed8a2)=毒伤=秒毒伤*(持续时间/打击间隔)，不超过秒毒伤
- 最全面的花瓣dps计算= p + d r ⋅ ⋅ p 1 ⋅ ⋅ c p ( p 2 + 1 ) ⋅ ⋅ t c {\displaystyle p+d_{r}\cdot {\frac {p_{1}\cdot c_{p}}{(p_{2}+1)\cdot t_{c}}}} ![{\displaystyle p+d_{r}\cdot {\frac {p_{1}\cdot c_{p}}{(p_{2}+1)\cdot t_{c}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/7c61f92c7d8dadfddf042266b5bf0fea50fb896d)
- ( ⋯ ⋯ ( ( ( − − 0.5 + c p ) m o d c m + f r ) m o d f c + c p ) m o d c m + f r ⋯ ⋯ ) m o d f c > c m {\displaystyle (\cdots (((-0.5+c_{p})modc_{m}+f_{r})modf_{c}+c_{p})modc_{m}+f_{r}\cdots )modf_{c}>c_{m}} ![{\displaystyle (\cdots (((-0.5+c_{p})modc_{m}+f_{r})modf_{c}+c_{p})modc_{m}+f_{r}\cdots )modf_{c}>c_{m}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/8b4eb8241c49490873ec75a48a14b9623f4069ae)且 p 1 {\displaystyle p_1} ![{\displaystyle p_{1}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/d7be59ddb0c9766220e8ce8f377114f53cc3e278)为满足的最少 c p {\displaystyle c_p } ![{\displaystyle c_{p}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/9883d98af8464330863a52a3250f8a95cfb1cea1)个数，若不存在取为任意充分大的数
- p 2 {\displaystyle p_2} ![{\displaystyle p_{2}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/b1dfb37c7627d244aba3ce4910633305c37a3945)为上述计算过程中取模运算左边减去右边的次数
- 适用范围：All
- 估算#1= p + d r ⋅ ⋅ p 1 ⋅ ⋅ c p ( p 2 + 1 ) ⋅ ⋅ t c {\displaystyle p+d_{r}\cdot {\frac {p_{1}\cdot c_{p}}{(p_{2}+1)\cdot t_{c}}}} ![{\displaystyle p+d_{r}\cdot {\frac {p_{1}\cdot c_{p}}{(p_{2}+1)\cdot t_{c}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/7c61f92c7d8dadfddf042266b5bf0fea50fb896d)
- ( ⋯ ⋯ ( − − 0.5 + p 1 ⋅ ⋅ f r ) m o d f c > c m {\displaystyle (\cdots (-0.5+p_{1}\cdot f_{r})modf_{c}>c_{m}} ![{\displaystyle (\cdots (-0.5+p_{1}\cdot f_{r})modf_{c}>c_{m}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/b1b626eca4f8b48a40998edd2e62dcfb939329bf)且 p 1 {\displaystyle p_1} ![{\displaystyle p_{1}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/d7be59ddb0c9766220e8ce8f377114f53cc3e278)为满足的最小正整数
- p 2 {\displaystyle p_2} ![{\displaystyle p_{2}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/b1dfb37c7627d244aba3ce4910633305c37a3945)为上述计算过程中取模运算左边减去右边的次数
- 适用范围：花瓣耐久低= { c p = O ( 1 ) } {\displaystyle \{c_{p}=O(1)\}} ![{\displaystyle \{c_{p}=O(1)\}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/506914fbe48d63c9fd39d6c4a22f5627c13d7518)
- 估算#1.1= p + d r ⋅ ⋅ p 1 ⋅ ⋅ c p ( p 2 + 1 ) ⋅ ⋅ t c {\displaystyle p+d_{r}\cdot {\frac {p_{1}\cdot c_{p}}{(p_{2}+1)\cdot t_{c}}}} ![{\displaystyle p+d_{r}\cdot {\frac {p_{1}\cdot c_{p}}{(p_{2}+1)\cdot t_{c}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/7c61f92c7d8dadfddf042266b5bf0fea50fb896d)
- ( ⋯ ⋯ ( p 1 ⋅ ⋅ t r ) m o d t c > i ⋅ ⋅ c m {\displaystyle (\cdots (p_{1}\cdot t_{r})modt_{c}>i\cdot c_{m}} ![{\displaystyle (\cdots (p_{1}\cdot t_{r})modt_{c}>i\cdot c_{m}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/2f8f90c726ccde5f22fda7c1d4e6ae17c1ecc0a6)且 p 1 {\displaystyle p_1} ![{\displaystyle p_{1}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/d7be59ddb0c9766220e8ce8f377114f53cc3e278)为满足的最小正整数
- p 2 {\displaystyle p_2} ![{\displaystyle p_{2}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/b1dfb37c7627d244aba3ce4910633305c37a3945)为上述计算过程中取模运算左边减去右边的次数
- 适用范围：花瓣耐久低= { c p = O ( 1 ) } {\displaystyle \{c_{p}=O(1)\}} ![{\displaystyle \{c_{p}=O(1)\}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/506914fbe48d63c9fd39d6c4a22f5627c13d7518)
- 估算#2= p + d r ⋅ ⋅ c m t c ⋅ ⋅ c p c m c p c m + t r t c {\displaystyle p+d_{r}\cdot {\frac {c_{m}}{t_{c}}}\cdot {\frac {\frac {c_{p}}{c_{m}}}{{\frac {c_{p}}{c_{m}}}+{\frac {t_{r}}{t_{c}}}}}} ![{\displaystyle p+d_{r}\cdot {\frac {c_{m}}{t_{c}}}\cdot {\frac {\frac {c_{p}}{c_{m}}}{{\frac {c_{p}}{c_{m}}}+{\frac {t_{r}}{t_{c}}}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/95744188cdc40e877b9cec631e0018b4f7f3502c)
- 适用范围：花瓣耐久极高= { c p >> 1 } {\displaystyle \{c_{p}>>1\}} ![{\displaystyle \{c_{p}>>1\}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/0cef09c1d9276742e52cfe55004acab2e5eb4ade)
- 估算#2.1= p + d r ⋅ ⋅ c m t c {\displaystyle p+d_{r}\cdot {\frac {c_{m}}{t_{c}}}} ![{\displaystyle p+d_{r}\cdot {\frac {c_{m}}{t_{c}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/ae420053f333d8ce7b727c99b206e13fa62895e9)
- 适用范围：花瓣耐久几乎可以看作无限
- 估算#3= p + d r ⋅ ⋅ c p c p + f r {\displaystyle p+d_{r}\cdot {\frac {c_{p}}{c_{p}+f_{r}}}} ![{\displaystyle p+d_{r}\cdot {\frac {c_{p}}{c_{p}+f_{r}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/e9d2631886ba9d034b3c900a57fe3d96140334ca)
- 适用范围：阴阳控制转速几乎为0= { r p << 1 } {\displaystyle \{r_{p}<<1\}} ![{\displaystyle \{r_{p}<<1\}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/db281ac92583e930ccb8beceeddfcfac20638139)
- 估算#3.1= p + d r ⋅ ⋅ i ⋅ ⋅ c p i ⋅ ⋅ c p + t r {\displaystyle p+d_{r}\cdot {\frac {i\cdot c_{p}}{i\cdot c_{p}+t_{r}}}} ![{\displaystyle p+d_{r}\cdot {\frac {i\cdot c_{p}}{i\cdot c_{p}+t_{r}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/c1d0c685a6b21552fc504d79228220e46d826d4d)
- 适用范围：阴阳控制转速几乎为0= { r p << 1 } {\displaystyle \{r_{p}<<1\}} ![{\displaystyle \{r_{p}<<1\}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/db281ac92583e930ccb8beceeddfcfac20638139)
- 估算#4= p {\displaystyle p} ![{\displaystyle p}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/dfcc36072e184473b3af68b0ce24a77b4ebed8a2)
- 适用范围：生物护甲高于花瓣伤害= { d r = 0 } {\displaystyle \{d_{r}=0\}} ![{\displaystyle \{d_{r}=0\}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/c715eafa105aa3be3ce53d5696ee995ae303af39)

## [筹码](筹码)适用的dps计算

- 估算#1= d r ⋅ ⋅ 1 − − 0.7 c m 0.3 0.7 c m ⋅ ⋅ t c + ( 1 − − 0.7 c m ) ⌈ ⌈ t r t c ⌉ ⌉ ⋅ ⋅ t c {\displaystyle d_{r}\cdot {\frac {\frac {1-0.7^{c_{m}}}{0.3}}{0.7^{c_{m}}\cdot t_{c}+(1-0.7^{c_{m}})\lceil {\frac {t_{r}}{t_{c}}}\rceil \cdot t_{c}}}} ![{\displaystyle d_{r}\cdot {\frac {\frac {1-0.7^{c_{m}}}{0.3}}{0.7^{c_{m}}\cdot t_{c}+(1-0.7^{c_{m}})\lceil {\frac {t_{r}}{t_{c}}}\rceil \cdot t_{c}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/48399e9ccb7de3cbf3589333088e0988c2f11031)
- 适用范围：筹码受一次伤害后摧毁，摧毁后必定或大概率需要旋转才能命中生物
- 估算#1.1= d r ⋅ ⋅ 1 0.3 ⌈ ⌈ t r t c ⌉ ⌉ ⋅ ⋅ t c {\displaystyle d_{r}\cdot {\frac {\frac {1}{0.3}}{\lceil {\frac {t_{r}}{t_{c}}}\rceil \cdot t_{c}}}} ![{\displaystyle d_{r}\cdot {\frac {\frac {1}{0.3}}{\lceil {\frac {t_{r}}{t_{c}}}\rceil \cdot t_{c}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/7da3d8d2700d30b0d6ff5278232b3dde9f4e617c)
- 适用范围：筹码受一次伤害后摧毁，摧毁后必定或大概率需要旋转才能命中生物，最高单次连击生物次数足够多
- 估算#1.2= d r ⋅ ⋅ 1 − − 0.7 c m 0.3 t c {\displaystyle d_{r}\cdot {\frac {\frac {1-0.7^{c_{m}}}{0.3}}{t_{c}}}} ![{\displaystyle d_{r}\cdot {\frac {\frac {1-0.7^{c_{m}}}{0.3}}{t_{c}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/acb0d97a54ce34cbcb5ca51931125fd280597ad5)
- 适用范围：筹码受一次伤害后摧毁，摧毁后必定或大概率需要旋转才能命中生物，摧毁后冷却花费时间不足旋转一圈所需时间
- 估算#2= d r ⋅ ⋅ c m t c + 0.3 ⋅ ⋅ c m ⋅ ⋅ t r {\displaystyle d_{r}\cdot {\frac {c_{m}}{t_{c}+0.3\cdot c_{m}\cdot t_{r}}}} ![{\displaystyle d_{r}\cdot {\frac {c_{m}}{t_{c}+0.3\cdot c_{m}\cdot t_{r}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/72dc436b015cc83b0ef17611ba4b5a561c6e9973)
- 适用范围：筹码受一次伤害后摧毁，摧毁后重新生成无需旋转就几乎命中原来的位置
- 估算#3= d r ⋅ ⋅ 1 0.3 t c + i 0.3 {\displaystyle d_{r}\cdot {\frac {\frac {1}{0.3}}{t_{c}+{\frac {i}{0.3}}}}} ![{\displaystyle d_{r}\cdot {\frac {\frac {1}{0.3}}{t_{c}+{\frac {i}{0.3}}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/f8adcd26fbfac181d517d18487717be9bf634495)
- 适用范围：阴阳控制转速几乎为0= { r p << 1 } {\displaystyle \{r_{p}<<1\}} ![{\displaystyle \{r_{p}<<1\}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/db281ac92583e930ccb8beceeddfcfac20638139)

更新后把0.7换成0.9，0.3换成0.1

## 碰撞流适用的dps计算

- i r {\displaystyle i_{r}} ![{\displaystyle i_{r}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/5a886454737f1e5380f82c5818fe94778bf300a3)=单次实际受伤= ( d m ∗ ∗ 1 1 + v D i s c − − a f ) ∏ ∏ ( 1 − − v T a l i s m a n ) {\displaystyle (d_{m}*{\frac {1}{1+v_{Disc}}}-a_{f})\prod (1-v_{Talisman})} ![{\displaystyle (d_{m}*{\frac {1}{1+v_{Disc}}}-a_{f})\prod (1-v_{Talisman})}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/60db6d840650bbb252aed2a83602bd07f45077ca)
- d r {\displaystyle d_r} ![{\displaystyle d_{r}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/e9dc2d074fc09ca897a229e02357889d32f51abd)= v C u t t e r + d f ∗ ∗ ( 1 + v S k i l l ) − − a m {\displaystyle v_{Cutter}+d_{f}*(1+v_{Skill})-a_{m}} ![{\displaystyle v_{Cutter}+d_{f}*(1+v_{Skill})-a_{m}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/8d95f7646decce9285bb8bc923e2442a46b189a3)
- 最全面的碰撞流dps计算= p + d r i {\displaystyle p+{\frac {d_{r}}{i}}} ![{\displaystyle p+{\frac {d_{r}}{i}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/a74070e68102544ca2373138d062bf6d9185ae97)
- f {\displaystyle f} ![{\displaystyle f}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/410ab7468f7585f2db6e09a6c6a53df496fe541a)= r f ∗ ∗ i i r {\displaystyle r_{f}*{\frac {i}{i_{r}}}} ![{\displaystyle r_{f}*{\frac {i}{i_{r}}}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/5fb13e7975b1aac8860ed1cb9bd6932a964b8dc2)
- 时间无限= { f > 1 } {\displaystyle \{f>1\}} ![{\displaystyle \{f>1\}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/c2d214d0de1fd642dfe19bc293714e970c11a223)
- 时间长（超过一个海绵周期）= { 0.5 ∗ ∗ ( 1 − − f ) 2 ∗ ∗ i r i ∗ ∗ v S p o n g e > h f } {\displaystyle \{0.5*(1-f)^{2}*{\frac {i_{r}}{i}}*v_{Sponge}>h_{f}\}} ![{\displaystyle \{0.5*(1-f)^{2}*{\frac {i_{r}}{i}}*v_{Sponge}>h_{f}\}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/1078ce1e0a1f5c4f9e54f9531c155adb9c8be56f)
- 时间短则相反
- 最全面的碰撞流总时间（时间长）计算= h f − − 0.5 ∗ ∗ ( 1 − − f ) 2 ∗ ∗ i r i ∗ ∗ v S p o n g e i r i − − r f ∗ ∗ v S p o n g e + v S p o n g e {\displaystyle {\frac {h_{f}-0.5*(1-f)^{2}*{\frac {i_{r}}{i}}*v_{Sponge}}{{\frac {i_{r}}{i}}-r_{f}}}*v_{Sponge}+v_{Sponge}} ![{\displaystyle {\frac {h_{f}-0.5*(1-f)^{2}*{\frac {i_{r}}{i}}*v_{Sponge}}{{\frac {i_{r}}{i}}-r_{f}}}*v_{Sponge}+v_{Sponge}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/36d990f192da404c5c01addcab9cae9dbd31fb22)
- 最全面的碰撞流总时间（时间短）计算= 2 ∗ ∗ h f ∗ ∗ i i r ∗ ∗ v S p o n g e + f ∗ ∗ v S p o n g e {\displaystyle {\sqrt {2*h_{f}*{\frac {i}{i_{r}}}*v_{Sponge}}}+f*v_{Sponge}} ![{\displaystyle {\sqrt {2*h_{f}*{\frac {i}{i_{r}}}*v_{Sponge}}}+f*v_{Sponge}}](https://services.fandom.com/mathoid-facade/v1/media/math/render/svg/55ac05b7726b385ddbf26aa30e82286f1bab47f8)
