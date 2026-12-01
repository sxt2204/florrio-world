---
title: "策略/基于C++写出的凭借随机数的合成概率计算器"
category: strategy
source_wiki: zh
source_url: "https://florrio.fandom.com/zh/wiki/策略/基于C++写出的凭借随机数的合成概率计算器"
page_id: 5465
source_bytes: 1745
last_edited: "2025-02-28T12:48:05Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
## 一次可以合成出多少更高级的花瓣

```
#include<bits/stdc++.h>
#include<windows.h>
using namespace std;
typedef long long ll;
int cnt,a,ai;
ll ansz[2005];
ll ans[2005];
int maxn,p,minn;
ll t,t1,n,nz,jd;
int pos;
double ansi[5];
inline int rrand(){
	int m;
	while(true){
		m = rand();
		if(m != 0&&m <= 32760) break;
	}
	return m;
}
int main(){
	a = ;//拥有原花瓣的数量
	n = 1000;
	p = ;//合成概率
	jd = ;//精度，可调整
	while(1){
		bool b = true;
		n *= 3;
		nz += n*3;
		memset(ansi,0.0,sizeof(ansi));

		for(int j = 1;j <= 3;j++){

			minn = a/5+1;
			maxn = 0;
			memset(ans,0,sizeof(ans));
			pos = 1;
			for(ll i = 1;i <= n;i++){
				t1 = clock();
				if(t != t1){
					t = t1;
					srand(t);
				}
				ai = a;
				cnt = 0;
				while(ai > 4){
					if(rrand()%100 < p){
						cnt++;
						ai -= 5;
					}
					else	ai -= (rrand()%4+1);
				}
				minn = min(minn,cnt);
				maxn = max(maxn,cnt);
				ans[cnt]++;
				ansz[cnt]++;
				if(100.0*i/n >= pos){

					printf("当前是第%d次测试 进度%d% 测试总量%lld\n",j,pos,n);
					pos += 1;
				}
			}
			for(int i = minn;i <= maxn;i++) ansi[j] += 1.0*i*ans[i]/n;
		}
		for(int i = 1;i <= 3;i++){
			for(int j = i+1;j <= 3;j++){
				if(ansi[i]-ansi[j] >= jd||ansi[i]-ansi[j] <= -jd)
					b = false;
			}
			printf("%.3lf ",ansi[i]);
		}
		cout << '\n';
		if(b) break;
	}
	freopen("rand64.out","w",stdout);//结果文档，包括最终合成多少个花瓣的概率和预期平均合成多少花瓣
	for(int i = minn;i <= maxn;i++){
		printf("%d %.8lf\n",i,ansz[i]*1.0/nz);
		ansi[0] += 1.0*i*ansz[i]/nz;
	}
	printf("%.6lf",ansi[0]);
	fclose(stdout);
	return 0;
}

```
