---
title: "策略/控制台合成plinko模拟器"
category: strategy
source_wiki: zh
source_url: "https://florrio.fandom.com/zh/wiki/策略/控制台合成plinko模拟器"
page_id: 8025
source_bytes: 12017
last_edited: "2026-05-25T09:37:54Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
此页面的作者是[Sqrt6361](User:Sqrt6361)，写评论时可以@，未经作者允许禁止修改 :D[<==FLORROOM](二/Florroom)策略/控制台合成plinko模拟器[PETALCRUSH==>](二/Petal Crush)

# 前言

你是否已经厌倦了纯AI编写的模拟器？你是否已经厌倦了超高复杂度算法的模拟器？又或者你完全不关心模拟器的质量？ 不管怎么说，这将是你见过最创新的模拟器：

- 使用O(n^1.5)时间复杂度计算概率，完胜所有现有包含计算概率算法的模拟器的O(n^2)，同时保持了至少1e-10的精度~~（常数多大你别管就对了，比O(n^2)快）~~
- 使用O(n^0.5)空间复杂度，完胜所有功能更少或更多的模拟器的O(n)，同时可以方便的读取数据
- 使用正态分布优化n>1e6，无论时间复杂度还是空间复杂度都只有O(1)，完胜所有模拟器的O(n)模拟，同时保持了至少1e-6的精度
- 合成只需要生成1个随机数，plinko只需要生成6个随机数，将随机成本压缩到极致
- AI成分为0！

而且，运行只需要一个控制台！ ![策略控制台合成plinko模拟器2](https://static.wikia.nocookie.net/florrio/images/c/c3/%E7%AD%96%E7%95%A5%E6%8E%A7%E5%88%B6%E5%8F%B0%E5%90%88%E6%88%90plinko%E6%A8%A1%E6%8B%9F%E5%99%A82.png/revision/latest/scale-to-width-down/200?cb=20260202153710&path-prefix=zh)

# 代码

```
<!DOCTYPE html>
<html lang="zh-CN">
<head>
	<script>
		const divisor=Math.sqrt(2*Math.PI),plinko1=0.995574951171875,plinko2=8.090953319333493709564208984375,plinkoResult=[4368/4368,25883/30251,1820/32071,560/32631,120/32751,16/32767,1/32768],plinkoMult=[0,1,2,3,5,20,500]
		const threshold=1e6
		console.log("threshold: Determines when the program needs to switch methods. Default: 1e6")
		let NDstep=function(i,l) {
			return (Math.exp(i**2/-2/l**2)+Math.exp((i+1)**2/-2/l**2))/divisor/2/l
		}
		console.log("NDstep: Calculates normal distribution step. i=Start of step. l=Step length.")
		let ND=function(u,s2,seed) {
			if(seed===undefined) {
				seed=Math.random()
				console.log("Generated seed: "+seed)
			}
			if(typeof(seed)!=="number" || typeof(u)!=="number" || typeof(s2)!=="number" || s2<0 || seed<0 || seed>1) {
				console.error("Unexpected input. Requires 2 or 3 numbers. s2 can not be negative and seed must be in [0,1] if given.")
				return
			}
			if(u!==0 || s2!==1) return Math.sqrt(s2)*ND(0,1,seed)+u
			if(seed<0.5) return -ND(0,1,1-seed)
			seed=2*seed-1
			let sum=0
			for(let i=0;i<=1e5;i++) sum+=NDstep(i,1e4)
			seed*=sum
			sum=0
			let step=0
			while(sum+NDstep(step,1e4)<seed && step<1e5) {
				sum+=NDstep(step,1e4)
				step++
			}
			return (step+(seed-sum)/NDstep(step,1e4))/1e4
		}
		console.log("ND: Calculates normal distribution. u=Average value. s2=Variance. seed=Number in [0,1]. Uses random number if not given.")
		let craftArray,lowerBound,upperBound,lastp,lastn
		console.log("craftArray: Shows distribution of craft result. craftArray[i][j]: Possibility for: i=Remain amount. j=Success crafts (over lowerBound).")
		let generateArray=function(p,n) {
			if(typeof(p)!=="number" || typeof(n)!=="number" || p<0 || p>1 || n<0 || Math.floor(n)!==n) {
				console.error("Unexpected input. Requires 2 numbers. p must be in [0,1] and n must be non-negative integer.")
				return
			}
			if(p===lastp && n===lastn) return
			if(n>threshold) {
				console.warn("Sample size is too large, array will not be generated.")
				return
			}
			lowerBound=0
			upperBound=0
			lastp=p
			lastn=n
			craftArray=new Array(6)
			for(let i=0;i<=5;i++) craftArray[i]=new Array(2).fill(0)
			craftArray[0][0]=1
			for(let i=1;i<=n;i++) {
				upperBound++
				for(let k=5;k>=1;k--) for(let j=0;j<=upperBound-lowerBound;j++) craftArray[k][j]=craftArray[k-1][j]
				for(let j=1;j<=upperBound-lowerBound;j++) craftArray[0][j]=p*craftArray[5][j-1]
				craftArray[0][0]=0
				for(let k=1;k<=4;k++) for(let j=0;j<=upperBound-lowerBound;j++) craftArray[k][j]+=(1-p)/4*craftArray[5][j]
				if(Math.max(craftArray[0][0],craftArray[1][0],craftArray[2][0],craftArray[3][0],craftArray[4][0])<1e-16) {
					lowerBound++
					for(let k=0;k<=5;k++) craftArray[k].splice(0,1)
				}
				if(Math.max(craftArray[0][upperBound-lowerBound],craftArray[1][upperBound-lowerBound],craftArray[2][upperBound-lowerBound],craftArray[3][upperBound-lowerBound],craftArray[4][upperBound-lowerBound])<1e-16) {
					upperBound--
				} else {
					for(let k=0;k<=5;k++) craftArray[k][upperBound-lowerBound+1]=0
				}
				if((i%10000===0 && i<100000) || i%100000===0) console.log("Progress: i="+i+", l="+lowerBound+", u="+upperBound)
			}
			return
		}
		console.log("generateArray: Generates craft array. p=Craft possibility. n=Petals using. n<="+threshold+".")
		let craftSimulate=function(p,n,seed) {
			if(seed===undefined) {
				seed=Math.random()
				console.log("Generated seed: "+seed)
			}
			if(typeof(seed)!=="number" || typeof(p)!=="number" || typeof(n)!=="number" || p<0 || p>1 || n<0 || Math.floor(n)!==n || seed<0 || seed>1) {
				console.error("Unexpected input. Requires 2 or 3 numbers. p must be in [0,1], n must be non-negative integer and seed must be in [0,1] if given.")
				return
			}
			if(n>threshold) {
				console.warn("Sample size is too large, using normal distribution approximation.")
				let q=(1-p)/4
				let expected=Math.max(p/(5*p+10*q)*n-p*(10*p+30*q)/(5*p+10*q)**2,0)
				let variance=Math.max(p**2/(5*p+10*q)**2*n**2+(-20*p**3-30*p**2*q+100*p*q**2)/(5*p+10*q)**3*n-expected**2,0)
				if(variance<1000) console.warn("The success rate is too extreme compared to the sample size. The approximation may not be good.")
				if(Math.abs(seed-0.5)>0.499999) console.warn("The seed is too extreme. The approximation may not be good.")
				console.log("Expected success: "+expected+" (+o(1))")
				console.log("Success variance: "+variance+" (+O(1))")
				console.log("Success: "+Math.max(Math.floor(ND(expected,variance,seed)+Math.random()),0))
				return
			}
			if(n>=1e4) {
				console.warn("Sample size is large, it will take some time.")
			}
			generateArray(p,n)
			let sum=0
			for(let k=0;k<=4;k++) for(let j=0;j<=upperBound-lowerBound;j++) sum+=craftArray[k][j]
			seed*=sum
			sum=0
			let step=0
			while(sum+craftArray[step%5][Math.floor(step/5)]<seed) {
				sum+=craftArray[step%5][Math.floor(step/5)]
				step++
			}
			console.log("Success: "+Math.floor(step/5+lowerBound)+", Remaining amount: "+(step%5))
			return
		}
		console.log("craftSimulate: Simulate craft. p=Craft possibility. n=Petals using. Uses normal distribution approximation for n>"+threshold+". seed=Number in [0,1]. Uses random number if not given.")
		let oneResult=function(p,n,seed) {
			if(seed===undefined) {
				seed=Math.random()
				console.log("Generated seed: "+seed)
			}
			if(typeof(seed)!=="number" || typeof(p)!=="number" || typeof(n)!=="number" || p<0 || p>1 || n<0 || Math.floor(n)!==n || seed<0 || seed>1) {
				console.error("Unexpected input. Requires 2 or 3 numbers. p must be in [0,1], n must be non-negative integer and seed must be in [0,1] if given.")
				return
			}
			if(n>threshold) {
				console.warn("Sample size is too large, result will not be generated.")
				return
			}
			let lowerBoundG=0,upperBoundG=0,gambleArray=[1,0]
			for(let i=1;i<=n;i++) {
				upperBoundG++
				for(let j=upperBoundG-lowerBoundG;j>=1;j--) gambleArray[j]=(1-p)*gambleArray[j]+p*gambleArray[j-1]
				gambleArray[0]*=(1-p)
				if(gambleArray[0]<1e-16) {
					lowerBoundG++
					gambleArray.splice(0,1)
				}
				if(gambleArray[upperBoundG-lowerBoundG]<1e-16) {
					upperBoundG--
				} else {
					gambleArray[upperBoundG-lowerBoundG+1]=0
				}
				if((i%100000===0 && i<1000000) || i%1000000===0) console.log("Progress: i="+i+", l="+lowerBoundG+", u="+upperBoundG)
			}
			let sum=0
			for(let j=0;j<=upperBoundG-lowerBoundG;j++) sum+=gambleArray[j]
			seed*=sum
			sum=0
			let amount=0
			while(sum+gambleArray[amount]<seed) {
				sum+=gambleArray[amount]
				amount++
			}
			return lowerBoundG+amount
		}
		console.log("oneResult: Generates one result of gamble. p=Result possibility. n=Chips using. n<="+threshold+". seed=Number in [0,1]. Uses random number if not given.")
		let gambleSimulate=function(n,seed) {
			if(seed===undefined) {
				seed=[Math.random(),Math.random(),Math.random(),Math.random(),Math.random(),Math.random()]
				console.log("Generated seed: ",seed.toString())
			}
			if(typeof(seed)!=="object" || typeof(n)!=="number" || n<0 || Math.floor(n)!==n) {
				console.error("Unexpected input. Requires 1 number, or 1 number and an array. n must be non-negative integer and seed must be array if given.")
				return
			}
			for(let i=0;i<=5;i++) if(seed.hasOwnProperty(i)===false || typeof(seed[i])!=="number" || seed[i]<0 || seed[i]>1) {
				console.error("Unexpected input. Seed must be array of 6 numbers in [0,1] if given.")
				return
			}
			if(n>threshold) {
				console.warn("Sample size is too large, using normal distribution approximation.")
				if(n<1e7) console.warn("The jackpot possibility is too extreme compared to the sample size. The approximation may not be good.")
				let gambleResult=new Array(7)
				for(let i=6;i>=1;i--) {
					if(Math.abs(seed[i-1]-0.5)>0.499999) console.warn("A seed is too extreme. The approximation may not be good.")
					gambleResult[i]=ND(n*plinkoResult[i],n*(plinkoResult[i]-plinkoResult[i]**2),seed[i-1])
					gambleResult[i]=Math.max(Math.floor(gambleResult[i]+Math.random()),0)
					n-=gambleResult[i]
				}
				gambleResult[0]=n
				for(let i=0;i<=6;i++) console.log(plinkoMult[i]+"x: "+gambleResult[i])
				let total=0
				for(let i=1;i<=6;i++) total+=plinkoMult[i]*gambleResult[i]
				console.log("Total chip back: "+total)
				return
			}
			if(n>=1e5) {
				console.warn("Sample size is large, it will take some time.")
			}
			let gambleResult=new Array(7)
			for(let i=6;i>=1;i--) {
				gambleResult[i]=oneResult(plinkoResult[i],n,seed[i-1])
				n-=gambleResult[i]
			}
			gambleResult[0]=n
			for(let i=0;i<=6;i++) console.log(plinkoMult[i]+"x: "+gambleResult[i])
			let total=0
			for(let i=1;i<=6;i++) total+=plinkoMult[i]*gambleResult[i]
			console.log("Total chip back: "+total)
			return
		}
		console.log("gambleSimulate: Simulate gamble. n=Chips using. Uses normal distribution approximation for n>"+threshold+". seed=Array of 6 numbers in [0,1]. Uses an array of random number if not given.")
	</script>
</head>
<body>
	<span style="color: #ffdfff; font-size: 30px">Useless functions in console.</span>
</body>
</html>

```

# 使用方法

### 1.控制台执行

只需要复制粘贴<script>到</script>的中间部分，不包含script标签，然后在控制台按说明调用函数 但是每次刷新页面后需要复制粘贴

### 2.保存后执行

新建一个文本文档，复制粘贴全部代码，然后将文本文档的后缀改为.html，打开后在控制台按说明调用函数 更方便多次使用

# 使用说明

变量threshold是阈值，可以在文本里直接修改也可以在控制台临时修改（需要把const改成let或var），决定了什么时候将模拟改为正态分布，以下均为函数 ND：计算正态分布，u为均值，s2为方差，seed为[0,1]内的数，可以加也可以不加，不加就会生成一个[0,1]内的随机数代替 ND的调用：ND(0,1)可以生成一个标准正态分布的随机变量，ND(0,1,0.5)=0，ND(0,1,0.95)≈1.645，ND(3,4,0.95)≈6.290 craftSimulate：模拟合成，p为合成概率，不支持百分数形式的输入，只支持小数，n为花瓣数量，seed同上 craftSimulate的调用：craftSimulate(0.32,5)可以用5个花瓣进行一次随机的32%成功概率的合成，craftSimulate(1,52)必定得到10个高一级花瓣，剩余2个花瓣，craftSimulate(0.04,10000,0.1)得到139个高一级花瓣，剩余3个花瓣，craftSimulate(0.04,10000,0.95)得到173个高一级花瓣，剩余4个花瓣 gambleSimulate：模拟plinko，n为筹码数量，seed最好不加，加了必须严格按照开头的格式调用 调用见开头图片

# 数学原理

正态分布估算使用的是"四60%舍，五50%入"取整，所以对相同种子也有不超过1的随机浮动，属正常现象，想要用四舍五入可以把Math.floor(一堆东西+Math.random())改为Math.floor(一堆东西+0.5) ↓6361的草稿纸↓ ![策略控制台合成plinko模拟器1](https://static.wikia.nocookie.net/florrio/images/2/2b/%E7%AD%96%E7%95%A5%E6%8E%A7%E5%88%B6%E5%8F%B0%E5%90%88%E6%88%90plinko%E6%A8%A1%E6%8B%9F%E5%99%A81.png/revision/latest/scale-to-width-down/200?cb=20260202153643&path-prefix=zh)
