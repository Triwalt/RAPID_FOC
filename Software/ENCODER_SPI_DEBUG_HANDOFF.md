# Encoder SPI 调试交接记录

日期：2026-03-06  
工程：`E:\Project\RAPID_FOC\Software`  
目标：验证 `ENC1` 所接绝对值编码器（按 AS5047P 协议假设）在当前 H743 平台上的 SPI 读取可行性，并通过 `USART2` 将结果输出到上位机。

## 1. 当前结论摘要

- 板级引脚映射已确认正确：`ENC1` 连接在 `SPI1`，不是参考 `F405` 工程里的 `SPI3`。
- 串口链路正常：`USART2` 通过 `COM8` 能稳定打印调试信息。
- 单帧读取已被修正为两帧读取，但现象没有改善。
- 降低 SPI 速率、增加 `CS` 高电平间隔后，串口诊断输出仍完全一致。
- 当前最稳定的观测结果是：

```text
diag cmd=FFFF rx1=C001 rx2=C000 p=0 ef=1 errfl=8000 ep=1 eef=0
```

这说明：
- 读命令已经正确发出（`cmd=FFFF`）
- 器件/总线稳定返回错误帧（`rx2=C000`，`EF=1`）
- 进一步读取 `ERRFL` 得到 `8000`，其奇偶校验本身不通过（`ep=1`），因此这个错误寄存器响应本身也不可信

当前故障尚未定位到唯一根因，但已经基本排除：
- 错用 `SPI3`
- 单帧读取协议错误
- 串口输出异常
- 仅仅是 SPI 速率过高
- 仅仅是 `CS` 帧间高电平间隔过短

## 2. 板级连接确认

依据用户提供的 `spi_enc1` 原理图截图，确认连接如下：

- `ENC1_SPI_NSS` -> `PA4`
- `ENC1_SPI_SCK` -> `PA5`
- `ENC1_SPI_MISO` -> `PA6`
- `ENC1_SPI_MOSI` -> `PA7`
- `HOST_UART_TX` -> `PD5`
- `HOST_UART_RX` -> `PD6`

因此本板应使用：
- `SPI1`
- 软件片选 `PA4`
- `USART2`

这与当前工程的板级映射一致。

## 3. 参考工程对照

用于参考的 F405 工程路径：

- `E:\Project\servo_F405\servo_hub-master\embedded_project\F405\Board\bsp_api.c`
- `E:\Project\servo_F405\servo_hub-master\embedded_project\F405\Board\board.h`
- `E:\Project\servo_F405\servo_hub-master\embedded_project\F405\Core\Src\spi.c`

从参考工程提取到的有效经验：

- 编码器采用两帧读取：
  1. 发送读命令
  2. 短延时
  3. 发送 `0x0000` 取回结果
- `DataSize = 16bit`
- `CPOL = LOW`
- `CPHA = 2EDGE`
- `BaudRatePrescaler = 16`

但参考工程使用的是：
- `SPI3`
- 不同板级 `CS` 引脚

所以只能借鉴协议和时序，不能照搬外设编号和引脚。

## 4. 当前代码状态

### 4.1 关键文件

- `E:\Project\RAPID_FOC\Software\Core\Src\main.c`
- `E:\Project\RAPID_FOC\Software\Core\Inc\main.h`
- `E:\Project\RAPID_FOC\Software\Software.ioc`

### 4.2 当前关键实现

已实现内容：

- 软件片选宏：`SPI_CS0_L` / `SPI_CS0_H`
- `SPIx_ReadWriteByte()` 基于 `HAL_SPI_TransmitReceive(&hspi1, ...)`
- 两帧读 `ANGLECOM`
- 校验返回帧 parity 和 `EF`
- 串口输出诊断信息

当前 `main.c` 中与编码器相关的重要逻辑包括：

- `AS5047P_CS_HIGH_DELAY`：`2000U`
- `AS5047P_ReadRaw()`：两帧读取
- `AS5047P_ReadErrfl()`：错误寄存器读取
- `Encoder_TestTask()`：每 10ms 打印诊断结果

### 4.3 当前 SPI 配置

当前工程实际配置（以当前文件为准）：

- `Mode = SPI_MODE_MASTER`
- `Direction = SPI_DIRECTION_2LINES`
- `DataSize = SPI_DATASIZE_16BIT`
- `CLKPolarity = SPI_POLARITY_LOW`
- `CLKPhase = SPI_PHASE_2EDGE`
- `NSS = SPI_NSS_SOFT`
- `BaudRatePrescaler = SPI_BAUDRATEPRESCALER_128`
- `NSSPMode = SPI_NSS_PULSE_ENABLE`
- `MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_ENABLE`
- `IOSwap = SPI_IO_SWAP_DISABLE`

注意：在对话过程中曾尝试“关闭 `NSSPMode`”，但**当前工作区文件复核结果显示**，`main.c` 和 `Software.ioc` 中 `NSSPMode` 仍然是 `SPI_NSS_PULSE_ENABLE`。交接者请以文件当前状态为准，不要只依赖对话描述。

## 5. 构建与烧录方式

### 5.1 原因

该工程是 `MDK-ARM` 工程，没有现成可直接使用的 GCC/CMake 构建脚本。为便于快速验证，调试期间采用了临时 GCC 构建方案。

### 5.2 构建产物

构建目录：

- `E:\Project\RAPID_FOC\Software\gcc-build`

主要产物：

- `E:\Project\RAPID_FOC\Software\gcc-build\Software.elf`
- `E:\Project\RAPID_FOC\Software\gcc-build\Software.map`
- `E:\Project\RAPID_FOC\Software\gcc-build\STM32H743VGTx_FLASH.ld`

### 5.3 使用工具

- 编译器：`D:\ST\STM32CubeCLT_1.18.0\GNU-tools-for-STM32\bin\arm-none-eabi-gcc.exe`
- 烧录器：`D:\ST\STM32CubeCLT_1.18.0\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe`
- 串口查看：PowerShell `System.IO.Ports.SerialPort`，端口 `COM8`，波特率 `115200`

### 5.4 烧录结果

调试过程中多次烧录，烧录均成功。

稳定识别信息：

- `ST-LINK SN = 17003700160000543233574E`
- `Device ID = 0x450`
- `Device name = STM32H7xx`
- `Voltage ≈ 3.22V`

## 6. 调试时间线（按实际推进顺序）

### 阶段 1：初版实现

按用户提供的调用方式，在 `main.c` 中实现：

- 手动 `CS`
- SPI 读取
- 在主循环定时读取角度
- `USART2` 打印结果

初版逻辑采用了**单帧读取**：

```c
SPI_CS0_L;
rawVal = SPIx_ReadWriteByte(0xFFFF);
SPI_CS0_H;
```

现象：

- 串口持续打印 `encoder read error`

### 阶段 2：对照 F405 参考工程

对照 `servo_F405` 中 `AS5047P_ReadMotorAngle()` 后发现：

- 参考实现不是单帧读取，而是**两帧读取**
- 第 1 帧发读命令
- 第 2 帧发 `0x0000` 取结果

因此将当前 H743 工程改为两帧读取。

### 阶段 3：确认板级映射

用户提供原理图后，确认：

- 本板编码器确实接在 `SPI1`
- `PA4/PA5/PA6/PA7` 是正确引脚
- `USART2` 对应 `PD5/PD6` 也正确

结论：

- 不能再沿着“是不是该改成 SPI3”这个方向继续怀疑

### 阶段 4：两帧读取上板验证

将两帧读取版本烧录并通过 `COM8` 观察，现象仍然是：

- 持续报错

说明单帧/两帧问题虽然是软件协议问题，但不是最终根因。

### 阶段 5：用户调整 SPI 软件 NSS 方向

用户说明已调整 SPI 软件 NSS 相关配置，并继续验证。

当前可确认的工程状态：

- `NSS = SPI_NSS_SOFT`
- `BaudRatePrescaler = 128`
- 波特率约 `625 kbit/s`

### 阶段 6：加入诊断输出

为了避免只看“成功/失败”，在串口中增加诊断字段：

- `cmd`：发出的命令帧
- `rx1`：第一帧返回值
- `rx2`：第二帧返回值（实际角度响应）
- `p`：`rx2` 的 parity 校验结果
- `ef`：`rx2` 的错误位
- `errfl`：若 `ef=1`，再读取 `ERRFL`
- `ep`：`ERRFL` 响应的 parity 校验结果
- `eef`：`ERRFL` 响应中的错误位

烧录后，`COM8` 上稳定输出：

```text
diag cmd=FFFF rx1=C001 rx2=C000 p=0 ef=1 errfl=8000 ep=1 eef=0
```

### 阶段 7：尝试降低速率、增加帧间隔

继续尝试：

- 保持 `BaudRatePrescaler = 128`
- 增加 `CS` 高电平间隔（`AS5047P_CS_HIGH_DELAY = 2000U`）
- 曾尝试沿着“关闭 `NSSPMode`”方向推进

再次烧录并观察 `COM8`：

- 输出**完全不变**
- 仍然是：

```text
diag cmd=FFFF rx1=C001 rx2=C000 p=0 ef=1 errfl=8000 ep=1 eef=0
```

由此可得：

- 问题不是简单的 SPI 速度过高
- 问题也不是简单的帧间高电平间隔不足

## 7. 对诊断输出的解释

### 7.1 `cmd=FFFF`

这是合理的。

原因：

- `ANGLECOM = 0x3FFF`
- 加 `READ` 位：`0x3FFF | 0x4000 = 0x7FFF`
- 再补 parity 位后得到 `0xFFFF`

因此，`cmd=FFFF` 本身不是异常。

### 7.2 `rx1=C001`

第一帧返回值通常不用于本次读取结果，它更像：

- 上一个事务的残留响应
- 无效响应
- 错误状态响应

这里只能说明第一帧返回也带有错误位特征。

### 7.3 `rx2=C000`

这是当前最关键的观测。

二进制含义大致可理解为：

- parity 正常（`p=0`）
- `EF=1`
- 数据域为 `0x0000`

说明：

- 从 MCU 视角，收到的是“格式上自洽但明确报错”的返回帧
- 这不像纯随机噪声，更像器件/总线处于固定错误状态

### 7.4 `errfl=8000`

读取 `ERRFL` 得到 `0x8000`，并且：

- `ep=1`：说明这个返回帧 parity 不通过
- `eef=0`：错误位未置位

这个组合不太正常，因此当前 `ERRFL` 读数**不能作为可信错误来源**。

## 8. 当前尚未排除的高概率原因

以下方向仍值得继续验证：

1. **SPI 采样边沿仍不匹配**
   - 当前为 `CPOL=0`、`CPHA=2EDGE`
   - 下一步建议实际尝试切到另一组相位/极性组合做 A/B 对比

2. **编码器并非按当前假设的 AS5047P 协议工作**
   - 需要确认芯片丝印或 BOM
   - 若不是 AS5047P，当前命令格式可能从根上就不对

3. **编码器侧仍存在额外硬件前置条件**
   - 供电、复位、模式脚、使能、电平转换、前级隔离/保护元件
   - 原理图截图中 MCU 侧引脚正确，但未完整覆盖传感器外围器件

4. **MISO 路径存在固定偏置/被占用/被串扰**
   - 现象是固定返回特征值，而不是角度变化值
   - 需要示波器或逻辑分析仪确认总线波形

5. **软件层生成代码与预期配置不一致**
   - 交接时已发现“曾打算修改 `NSSPMode`，但当前文件仍是 `ENABLE`”这类现象
   - 后续每次试验前都应先核对 `main.c` 最终生成结果，而不是只看 `.ioc`

## 9. 建议的下一步（优先级从高到低）

### 建议 A：做 SPI 相位/极性 A/B 验证

优先尝试：

- `CPOL=0, CPHA=1EDGE`
- 如果无效，再试 `CPOL=1` 组合

每改一次只改一项，并保留当前诊断输出格式，便于直接比较串口结果是否发生变化。

### 建议 B：扩展诊断输出

在当前基础上继续增加：

- 读 `NOP(0x0000)` 事务时的完整返回
- 读 `ERRFL(0x0001)` 时第一帧/第二帧的原始值
- 读其他固定寄存器（若 datasheet 可确认）

目标是判断：

- 是否所有寄存器都稳定返回相同错误模式
- 还是仅 `ANGLECOM` 返回异常

### 建议 C：用逻辑分析仪抓波形

若条件允许，建议直接观察：

- `PA4 / CS`
- `PA5 / SCK`
- `PA6 / MISO`
- `PA7 / MOSI`

重点看：

- `MOSI` 是否确实发出 `0xFFFF`
- `MISO` 是否始终输出固定 `C000` 模式
- `CS` 帧间是否满足器件要求
- `SCK` 边沿与数据稳定区是否匹配

### 建议 D：确认编码器实际型号

若芯片不是 `AS5047P`，则应重新确认：

- 寄存器地址
- parity 规则
- 两帧/单帧要求
- 错误位定义

## 10. 当前串口验证方式

调试期间使用：

- 串口：`COM8`
- 波特率：`115200`

PowerShell 抓取逻辑为打开串口后读取若干秒并打印前几十行输出。当前串口链路是正常的，不需要再怀疑 USART2。

## 11. 交接者最先应做的三件事

1. 先打开以下文件确认**当前最终代码**状态：
   - `E:\Project\RAPID_FOC\Software\Core\Src\main.c`
   - `E:\Project\RAPID_FOC\Software\Software.ioc`

2. 在不删掉当前诊断输出的前提下，优先切换 SPI 相位做对比实验。

3. 如果相位切换仍无变化，立即上逻辑分析仪抓 `CS/SCK/MISO/MOSI` 四路波形，不建议继续只靠猜测改代码。

## 12. 附：本次调试中已经确认无误的点

- `SPI1` 外设选择正确
- `PA4/PA5/PA6/PA7` 编码器引脚映射正确
- `USART2` 与 `COM8` 通信正常
- `CS` 软件控制宏可正常工作
- 读命令构造 `cmd=FFFF` 合理
- 两帧读取逻辑已实现并已实机验证
- 重新构建与烧录链路稳定可用
