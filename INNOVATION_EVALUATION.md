# 基于产生式约束的自适应结构变异方法 - 创新点评估与实现方案

## 一、项目现状简要分析

### 1.1 现有 IR 机制（Squirrel 已有）

项目已有较完整的 IR 结构，定义于 `ast.h` 中：

- **IR 节点结构**：`type_`（IRTYPE）、`left_`/`right_`（子节点）、`op_`（IROperator）、`str_val_`/`int_val_`/`float_val_`（数据）、`data_type_`（语义类型）
- **IRTYPE**：与 AST 节点一一对应，如 kSelectStmt、kExpr、kTableRef 等
- **Unknown 机制**：已存在 `kUnknown` 类型（`define.h`）

**结论**：IR 建模与您描述的创新点高度重合，不宜作为主要创新点，可作为基础能力使用。

---

### 1.2 现有变异策略

| 维度 | 现状 | 问题 |
|------|------|------|
| 位置选择 | `mutate_all` 遍历所有 IR 节点，概率由 `lucky_enough_to_be_mutated(mutated_times)` 决定 | 无结构位置重要性区分 |
| 操作选择 | `mutate()` 内 `get_rand_int(3)` 均等选择 delete/insert/replace | 随机，无自适应 |
| 变异约束 | `strategy_replace` 用 `get_ir_from_library(type)` 按类型从库中随机取 IR | 类型级别约束，无产生式级约束 |
| 反馈利用 | 无 | 覆盖反馈未用于指导变异 |

---

### 1.3 覆盖反馈链路

- AFL 通过 `afl_queue_new_entry` 在发现新路径时调用 `save_interesting_query`
- 当前 `save_interesting_query` 仅将 SQL 加入 ir_library，**未回传至变异决策**
- 路径覆盖由 AFL 维护，变异器本身不参与 MAB 类决策

---

## 二、创新点理论可行性与效果预期

### 2.1 创新点一：IR 建模 —— 不单独作为创新

- 现有 IR 已具备统一结构和 Unknown 占位，建议作为背景与基础，不作为论文核心创新点。

---

### 2.2 创新点二：产生式约束的结构化变异

**理论可行性：高**

1. **语法来源**：项目使用 **Bison**（非 ANTLR），但 Bison 语法与 ANTLR 同为 CFG，规则形式等价，可从 `bison.y` / `bison_parser.output` 提取产生式。
2. **IR 与产生式映射**：IRTYPE 与 Bison 非终结符可对应（如 `kSelectStmt` ↔ `select_stmt`）。
3. **效果预期**：
   - 减少无效用例：按产生式合法展开，避免明显语法错误，提高可执行比例。
   - 建立“变异操作 → 结构结果”的对应关系：每次变异按规则展开，结果可预期。

**对路径覆盖的潜在提升：**

- 提高有效用例比例 → 相同时间能执行更多合法 SQL → 有机会触发更多路径。
- 间接作用，主要改善“质量”而非直接改变“搜索策略”。

---

### 2.3 创新点三：双层次自适应变异决策（MAB）

**理论可行性：中高**

1. **反馈可得性**：
   - `save_interesting_query` 在发现新路径时被调用。
   - 可在返回每个变异时记录 `(IRTYPE, 操作类型)`，在 `save_interesting_query` 时更新对应臂的收益。

2. **两层 MAB 的合理性**：
   - 位置层：不同 IR 类型（如 kWhereClause、kExpr）对覆盖的贡献不同。
   - 操作层：同一类型下不同产生式（如 Expr→BinaryExpr vs Expr→FunctionExpr）的替换效果不同；以产生式替换为臂，反馈归因更精准。
   - 通过 ε-greedy 和 Q 值更新，理论上能向“高价值位置 + 高价值产生式”倾斜。

3. **效果预期**：
   - **直接**：更多变异资源用于高价值位置和操作 → 更高效探索。
   - **间接**：饱和臂识别与重置可缓解局部最优，保持探索能力。

**操作臂设计（重要）**：

- **采用同类型产生式替换**，而非 delete/insert/replace。
- 操作臂 = 目标 IR 类型下的各个产生式：用产生式 P 展开/替换该类型节点即视为一次“操作”。
- 反馈更精准：当 `save_interesting_query` 触发时，可归因到“(IRTYPE, ProductionId)”——明确知道是“在类型 T 上应用产生式 P”带来了新覆盖。
- 与 delete/insert/replace 相比：后者是粗粒度结构操作，同一“replace”在不同上下文含义差异大；而产生式替换是语法级、确定性映射，归因清晰。

**实现难点**：

- 反馈粒度：需在接口层标注每个变异对应的 `(IRTYPE, ProductionId)`，以便正确归因。
- 需在 Mutator 中维护跨请求的 MAB 状态（Q 值、臂选择统计等）。

---

## 三、对路径覆盖数提升的总体判断

| 创新点 | 对路径覆盖的贡献方式 | 预期幅度 |
|--------|----------------------|----------|
| 产生式约束 | 提高有效用例比例，间接增加可执行 SQL 数量 | 中等 |
| 双层次 MAB | 将资源导向高价值变异，提高探索效率 | 中高 |
| 组合效果 | 有效用例更多 + 资源分配更优 | 有望明显提升 |

**结论**：在理论层面，两项创新（产生式约束 + 双层次 MAB）均具备可行性，组合使用有望提升路径覆盖数；建议通过实验验证并与其他方法做对比。

---

## 四、实现路线图

### 4.1 架构改动概览

```
┌─────────────────────────────────────────────────────────────────┐
│                     AFL / db_driver 接口层                        │
│  - afl_custom_fuzz_count / afl_custom_fuzz                        │
│  - save_interesting_query（需扩展为携带/更新 MAB 元数据）           │
└─────────────────────────────────────────────────────────────────┘
                                    │
                                    ▼
┌─────────────────────────────────────────────────────────────────┐
│              新增：ProductionConstraintMutator                    │
│  - 产生式表：IRTYPE → 合法产生式集合                                │
│  - 类型化结构复用：优先从 ir_library 中按产生式选取片段               │
└─────────────────────────────────────────────────────────────────┘
                                    │
                                    ▼
┌─────────────────────────────────────────────────────────────────┐
│              新增：MABDecisionEngine                              │
│  - 位置臂：按 IRTYPE 的 Q 值、ε-greedy 选变异位置                   │
│  - 操作臂：同类型产生式替换，按 (IRTYPE, ProductionId) 的 Q 值选操作 │
│  - 滑动窗口饱和臂识别与重置                                         │
└─────────────────────────────────────────────────────────────────┘
```

---

### 4.2 分阶段实现步骤

#### 阶段 1：产生式提取与 IR–产生式绑定

1. **从 Bison 提取产生式**
   - 解析 `bison_parser.output` 或 `bison.y`，提取形如 `A → B C` 的规则。
   - 建立 `IRTYPE ↔ Bison 非终结符` 的映射表（`define.h` 中 ALLTYPE 与 grammar 符号对应）。

2. **建立产生式约束表**
   - 文件：`srcs/internal/mysql/include/production_rules.h`（或按数据库分目录）。
   - 结构：`map<IRTYPE, vector<Production>>`，每个 Production 表示一种合法展开（如 left/right 子节点类型组合）。
   - 对 Optional 节点做规范化：拆成“存在/不存在”两条产生式。

3. **在 Mutator 中集成**
   - 将 `strategy_replace` / `strategy_insert` 改为：先查产生式表，只在合法产生式内选择展开方式。
   - `get_ir_from_library` 改为“类型化结构复用”：按产生式要求的子节点类型从 ir_library 中选取或生成。

---

#### 阶段 2：双层次 MAB 决策框架

1. **MAB 数据结构**
   - 位置臂：`map<IRTYPE, ArmStats>`，ArmStats 含 `{ trials, successes, Q }`。
   - 操作臂：`map<pair<IRTYPE, ProductionId>, ArmStats>`，表示“在类型 T 上应用产生式 P”的臂。

2. **决策流程**
   - 位置选择：用 ε=1/T 的 ε-greedy 在 IR 节点类型中选“本次要变异的类型”T。
   - 操作选择：给定类型 T 后，在该类型的合法产生式集合中，用 ε-greedy 选产生式 P；然后用 P 展开/替换目标节点（类型化结构复用）。
   - 修改 `mutate_all`：按 MAB 选出的 (IRTYPE, ProductionId) 进行“同类型产生式替换”变异。

3. **反馈更新**
   - 在 `get_next_mutated_query` 或等价接口处，记录 `last_mutation_meta_ = {ir_type, production_id}`。
   - 在 `save_interesting_query` 中：若当前保存的 SQL 来自最近一次返回的变异，则对 `(ir_type, production_id)` 对应臂做 success++，并更新 Q 值。

4. **饱和臂与重置**
   - 维护滑动窗口（如最近 W 次尝试），若某臂在窗口内无新覆盖，则重置其统计。
   - 具体窗口大小和重置策略可实验调参。

---

#### 阶段 3：反馈链路的接口扩展

当前限制：`save_interesting_query` 只收到 SQL 字符串，无法直接获知是哪个 (位置, 操作) 导致的。

**方案 A（推荐）**：在 Mutator 内部维护“最近一次返回的变异元数据”

- `get_next_mutated_query` 返回 SQL 时，同时设置 `last_mutation_meta_ = {ir_type, production_id}`。
- `save_interesting_query` 被调用时，若传入的 SQL 与最近返回的变异对应，则对 `(ir_type, production_id)` 臂更新 MAB。
- 需要处理“批量返回”的情况：每次 `afl_custom_fuzz` 返回时更新 `last_mutation_meta_`，则 `save_interesting_query` 可正确归因到最近一次“同类型产生式替换”。

**方案 B**：改造为“单变异 + 即时反馈”模式

- 修改 `afl_custom_fuzz_count` 只生成 1 个变异，由 AFL 执行后，通过新接口将执行结果（是否新路径）回传，再决定是否更新 MAB。这会改变与 AFL 的交互模式，工作量较大。

---

### 4.3 关键文件与修改点

| 文件 | 修改内容 |
|------|----------|
| `srcs/internal/mysql/include/define.h` | 无需改，IRTYPE 已足够 |
| `srcs/internal/mysql/parser/bison.y` | 仅读取，用于提取产生式 |
| **新建** `production_rules.h/cpp` | 产生式表、IR–产生式绑定 |
| `srcs/internal/mysql/include/mutator.h` | 增加 MAB 相关成员、last_mutation_meta_ |
| `srcs/internal/mysql/srcs/mutator.cpp` | 产生式约束变异、MAB 决策、反馈更新 |
| `srcs/db.h` | 如需，可扩展 `save_interesting_query` 签名 |
| `srcs/internal/mysql/mysql.cc` | 在调用 save_interesting_query 前确保 Mutator 能拿到正确上下文 |

---

### 4.4 实验验证建议

1. **消融实验**
   - 仅产生式约束 vs 原始
   - 仅 MAB vs 原始
   - 产生式约束 + MAB vs 原始

2. **指标**
   - 路径/边覆盖数（随时间的增长曲线）
   - 有效用例比例（可执行且语法合法）
   - 单位时间新路径发现速率

3. **对比基线**
   - Squirrel 原版
   - 其他 SQL 模糊测试工具（若有）

---

## 五、关于“IR 非创新”的论文表述建议

可将 IR 作为已有基础，重点突出：

1. **产生式约束**：从语法规则显式化为产生式集合，建立 IR–产生式绑定，实现“类型化结构复用”。
2. **双层次 MAB**：位置臂选 IR 类型，操作臂选同类型产生式替换（非 delete/insert/replace），ε-greedy、饱和臂重置，形成自适应变异资源分配；以产生式为操作臂使反馈归因更精准。
3. **组合创新**：在已有 IR 之上，通过产生式约束保证语法正确性，通过 MAB 提高探索效率，二者协同提升 DBMS 模糊测试的路径覆盖。

这样既尊重 Squirrel 的现有设计，又清晰区分您的贡献点。
