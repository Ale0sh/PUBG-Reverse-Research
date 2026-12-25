# PUBG 逆向研究学习

> *PUBG: Battlegrounds*（`TslGame.exe` / UE4）逆向工程学习记录 —— DMA 只读内存读取 · 地址 / 偏移重定位方法 · UE4 数据结构分析

> **本项目仅供逆向工程学习与技术研究使用。请勿用于任何违反法律法规或游戏服务条款的用途。使用本仓库内容所产生的一切后果由使用者自行承担，与作者无关。**

本仓库是个人对 *PUBG: Battlegrounds* 的逆向工程学习记录，仅用于学习操作系统内存、UE4 数据结构、指针加密与图形渲染相关知识：研究如何以 DMA 只读方式读取内存、如何定位与解密指针、如何在游戏更新后重新定位偏移，以及如何把世界坐标投影到屏幕。

不向目标进程写入任何数据，不向目标进程注入任何代码，所有读取经由 DMA 硬件以单次读 / scatter 批量读完成。

仓库分两部分：

- **学习源码**：`Code/` 下为完整 MSVC 工程，VS2022 x64 Release 直接编译，0 error / 0 warning；
- **方法手册**：[`Code/PUBG版本更新_自主重定位手册.md`](Code/PUBG版本更新_自主重定位手册.md) —— 游戏更新后，地址怎么找、基址怎么找、偏移怎么找、加密怎么解，逐层判据与自检清单完整给出。

---

## 研究内容

| 主题 | 内容 |
|---|---|
| 只读内存读取 | VMM / LeechCore 封装、进程与模块识别、scatter 批量读、TLB 刷新限频 |
| 指针解密 | XenuineDecrypt stub 字节解析与算子执行；对象 / 数组 / 密文数组三类指针解码；名称索引、Class / Outer 私有指针、血量密文块解密 |
| 数据结构分析 | UWorld → Level → Actors 遍历；Character / Vehicle / DroppedItem / DroppedItemGroup / AirDrop / DeadBox 的几何与名称判据识别 |
| 玩家数据 | 坐标校验、队伍号、名字、骨骼数组（raw 0x30：quat + 局部平移）、武器链 |
| 坐标投影 | 相机 POV → 视图 / 投影矩阵 → 屏幕坐标 |
| 覆盖层渲染 | D3D11 + Dear ImGui 透明覆盖窗口，自绘 Canvas，骨骼 / 方框 / 文本绘制 |
| 配置 | `settings.ini` 自动保存 |

---

## 目录

```
Code/
├─ Media.vcxproj                    MSVC 工程（x64 / Release / C++20）
├─ README.md                        模块速览
├─ PUBG版本更新_自主重定位手册.md    方法手册
├─ res/                             图标资源
├─ src/
│  ├─ app/                          应用窗口与主循环
│  ├─ core/                         配置（settings.ini）
│  ├─ gfx/                          图标、模型预览、噪声纹理
│  ├─ ui/                           覆盖层、菜单、Canvas、骨骼 / 方框 / 文本绘制
│  ├─ ImGuiTls.h
│  └─ backend/
│     ├─ GameRuntime.*              运行入口：初始化、后台读取线程编排
│     ├─ Common/                    Offset / Data / Entitys / Bone / Config / VectorHelper
│     ├─ Hack/                      Decrypt / GNames / Actors / Players / Vehicles / Items / Projects / Radar / ...
│     ├─ Utils/                     ue4math（vector / rotator / quat / matrix / transform）、工具与诊断
│     ├─ DMALibrary/                VMM / LeechCore 封装、进程与模块识别、scatter 读
│     ├─ nlohmann/                  JSON（第三方）
│     └─ cJSON/                     JSON（第三方）
└─ third_party/imgui/               Dear ImGui
```

---

## 读取链路

```
进程识别 → 模块基址 / 镜像大小
      │
      ▼
XenuineDecrypt 槽 → stub 字节解析 → 算子表（旋转 / 加减 / 异或）
      │
      ▼
   UWorld ── 对象首 8 字节 vtable 必须落在模块映像内（自检）
      │
      ├─ CurrentLevel / Levels（TArray<ULevel*>）
      │      └─ Actors / ActorsForGC（密文数组指针，先解后明文）
      ├─ GameState / LocalPlayer / PlayerController → AcknowledgedPawn
      └─ Camera（POV：Location / Rotation / FOV）
                │
                ▼
 Actors::Update  —— 几何判据识别 Character / Vehicle / DroppedItem / DroppedItemGroup / AirDrop / DeadBox
 Players::Update —— 坐标校验、血量密文块解密、队伍号、名字、骨骼数组（raw 0x30：quat + 局部平移）、武器链
                │
                ▼
 Overlay（D3D11 + ImGui）—— 世界坐标 → 屏幕投影 → 绘制
```

---

## 更新后怎么自己重定位（速览）

1. **先判断要不要重找**：读新镜像的身份指纹，三态判定（沿用 / 局部重找 / 全面重找）。
2. **定位解密 stub 槽**：扫候选槽 → 读 `0x40` 字节 → 解析算子表（判据：至少一次位旋转 + 至少一个 32 位立即数）。
3. **解 UWorld**：对象 vtable 必须落在模块映像内，再沿 `CurrentLevel → Actors` TArray 头逐级验证。
4. **解名字表**：用 `PersistentLevel` / `None` 锚点自证布局组合，通过后才缓存。
5. **沿指针链找字段**：每一跳用对应的指针判据 + 计数约束 + 几何 / 名字判据独立验证。
6. **每层做完跑自检清单**；不确定的字段不填猜测常量。

每一步的判据、伪代码、常见 FAIL 表现与修正方法，见 **[`Code/PUBG版本更新_自主重定位手册.md`](Code/PUBG版本更新_自主重定位手册.md)**。

---

## 构建

| 项 | 要求 |
|---|---|
| 工具链 | Visual Studio 2022（v143），C++20，x64 |
| 配置 | `Release|x64`（工程 `Code/Media.vcxproj`） |
| 第三方 | Dear ImGui（已内置 `Code/third_party/imgui`）；`vmm.lib` / `leechcore.lib`（已内置 `Code/src/backend/DMALibrary/libs`） |
| 链接库 | d3d11 / d3dcompiler / dxgi / windowscodecs / ole32 / dwmapi / ws2_32 / wsock32 / bcrypt / crypt32 / setupapi |
| 验收 | Release x64 全量重编译 0 error / 0 warning |

---

## 纪律

- 只读：不写进程内存，不改进程状态。
- 一次只改一个变量，改完立刻验证。
- 记录 RVA 与判据，不记录随启动变化的绝对地址。
- 找不到就标注待验证，不把猜测写成结论。

---

## 免责声明

1. 本仓库全部内容仅用于逆向工程、计算机系统原理、内存管理、图形渲染等技术的个人学习、研究与技术交流，**不构成任何形式的软件发布、外挂制作、使用教程或使用建议**。
2. 本仓库不提供任何可执行文件、成品工具或商业服务，全部为学习性质的源代码与文字笔记；内容可能过时、不完整或存在错误，不保证准确性、可用性、时效性与适用性。
3. 本仓库作者反对、不参与、不鼓励任何破坏计算机信息系统安全、非法获取计算机信息系统数据、干扰网络正常功能、侵犯第三方合法权益，或违反当地法律法规及游戏服务条款的行为。
4. 任何人下载、克隆、查阅、引用、修改或传播本仓库内容前，应自行确认其行为符合所在地法律法规与相关软件的服务条款，并自行承担全部责任。
5. 因使用、引用、修改、传播本仓库任何内容（包括但不限于代码、偏移、常量、文档、思路）所产生的一切后果——包括但不限于账号封禁、数据丢失、设备损坏、经济损失、民事纠纷、行政处罚或刑事责任——均由使用者自行承担，本仓库作者不承担任何直接、间接、连带或补充责任。
6. 本仓库作者未授权任何人将本仓库内容用于前述禁止用途；任何第三方行为均属其个人行为，与作者无关。
7. 如本仓库内容侵犯了第三方合法权益，请通过下方 Q 群联系作者删除，核实后第一时间处理。
8. 一旦访问、下载、克隆或以任何方式使用本仓库内容，即视为已完整阅读、理解并同意上述全部声明。

> **说明：内容为即兴整理，难免有写得不好、做得不到位的地方，欢迎加下方 Q 群一起讨论、指出问题；想了解更多细节，欢迎进群交流学习。**

**总结：本项目仅供学习、立项参考与研究使用；由此产生的一切后果，与原作者无关。**

> **为什么只放这么点东西：** 不敢再传任何 Release 了——之前传过一个项目，啥也没干，啪一下号就没了；换小号重来，一样的结果。所以代码不敢写得太绝，能放出来的也就这么些，有点技术的话拿下去自己补、自己用还是可以的。另外作者电脑上 DMA 硬件的变量太多，有些地方是不是真有 bug 作者自己也不确定，真碰上了欢迎进群聊。

---

## 交流

公开技术探讨 Q 群：**1102821216**（问题反馈、使用交流）

需要全量 SDK 的可以进群拿，群里没看到文件就 @ 一下群主，看到就会发；要是迟迟没回，那多半是睡死了……

喜欢就留个 Star，对您长期有帮助就留个关注吧~