---
title: "策略/新花瓣DPS计算器"
category: strategy
source_wiki: zh
source_url: "https://florrio.fandom.com/zh/wiki/策略/新花瓣DPS计算器"
page_id: 8079
source_bytes: 2971
last_edited: "2026-06-04T11:01:20Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
后面单花瓣dps以及其他套装的dps需要补充 不同套装的dps: 如未有特殊说明均为[花瓣](花瓣) 三角轮(9tri+1fas,三级转速，青冷却) dps:223909 真死轮（6灰尘+1刺果+3小扁豆，不点转速，满冷却，2级重瓣） 注：满冷却下灰尘>轻>大米 dps:662645(同级理论最高） <br> 直接给代码（c++)运行即可

```
#include<bits/stdc++.h>
using namespace std;
#define int long long
//花瓣dps计算器
//作者lydsy_oj
//使用说明:测试花瓣理论dps,实际会有误差
//不推荐用某些方法使dps接近理论,比如把转速无限接近2pi,大概率转空影响实际dps
//花瓣接近生物时假设此次接近可以消耗光耐久,每一帧消耗一次
//部分花瓣(比如米)配速不够,可以用三个青+lentil解决或用阴阳,这里假设配速足够
//比如基本无冷却耐久天赋刺果输入2.5 10 10 1 0
double cd[15]={1.0,0.9,0.81,0.729,0.6561,0.52488,0.419904,0.3359232,0.26873856,0.188116992};
double nj[15]={1.0,1.15,1.3225,1.520875,1.74900625,2.0113571875,2.3130607656,2.6600198805,3.0590228625,4.0455577357};
string name[15]={"none","c","un","r","e","l","m","ul","s","et"};
signed main(){
   while(1){
       cout<<"依次输入冷却,耐久,伤害,子瓣,刺果(不带0,下级1,同级2),花瓣耐久天赋等级(没点0,et为9),均为common数据"<<endl;
       double x2;cin>>x2;
       int y2;cin>>y2;
       double z2;cin>>z2;
       int k2;cin>>k2;
       double cg;cin>>cg;//同级1.5,下级0.5
       int nk;cin>>nk;
       y2=y2*1.0*nj[nk];
       for(int j=0;j<=9;j++){//冷却等级,从none->et
       cout<<name[j]<<" cd:"<<endl;
       double x=x2*cd[j];
       x=max(x,0.05);
       int y=y2;
       double z=z2;
       int k=k2;
       y*=81;
       double arm=0;
       double base=0.8;//生物护甲(原始0.8)
       double parm=0.0;//破甲
       if(cg==1)parm=0.5;
       else if(cg==2)parm=1.5;
       //同级刺国-1.5,下-0.5,基础0.8
       int tishang=10;//基础体伤
       for(int i=-3;i<=3;i++){//-3级------+3其
           if(i<=0)y/=3;
           if(i==-3)arm==base/27;
           if(i==-2)arm=base/9;
           if(i==-1)arm=base/3;
           if(i==0)arm=base;
           if(i>=1)arm*=3,tishang*=3;
           int cs;
           if(y%(tishang*k)==0)cs=y/(tishang*k);
           else cs=y/(tishang*k)+1;//单子瓣1次耐久击打次数
           cs=max(cs,1ll);
           double t=0.05*cs;//炸裂时间
           t+=x;//冷却时间
           //在t时间内,击打了cs次
           double st=cs*1.0/t;
           st=st*2.55;//比上基本的伤害频率(基本炸裂0.05s+cd2.5s)
           printf("%lld",i);
           cout<<":";
           printf("%.6lf\n",max(0.00,st*(z-arm*k+parm*k))/2.55*729);//如果测试相对于基本的dps/10,common级别/2.55,如果等级以上直接乘若个3
       }
       cout<<endl;
       }
   }
   return 0;
}

```
