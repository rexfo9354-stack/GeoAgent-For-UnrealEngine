# ARCHITECTURE.md

## 架构原则

采用：

-   分层架构
-   Plugin模块化
-   Subsystem服务
-   EventBus通信
-   Component组合模式
-   数据驱动模型

## 模块方向

Presentation

↓

Domain

↓

Service

↓

Infrastructure

↓

Core

禁止：

-   Singleton
-   UI直接修改业务状态
-   Actor保存业务规则
-   模块跨层调用

## UE规范

UObject成员必须：

UPROPERTY()

非拥有引用：

TWeakObjectPtr

资源：

TSoftObjectPtr

## 性能原则

禁止：

-   无理由Tick
-   同步大量加载
-   全设备Actor常驻

采用：

-   Async Loading
-   World Partition
-   Event Driven
