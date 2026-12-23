#include "cpu_common.h"

/* 每个阶段通过 CPU 结构体中的暂存值传递数据。请补全以下六个阶段。 */
void fetch(CPU *cpu)
{
    /* TODO: 校验指令和寄存器编码，处理 halt，读取寄存器编号和立即数，计算 valP。 */
    // 从 pc 读取首字节，拆出指令类别和功能码。
    uint64_t pos=cpu->pc,x=read_mem(cpu,pos,1);
    if(cpu->stat!=AOK) return;
    cpu->icode=x>>4; cpu->ifun=x&15;
    int flr=0,flc=0;
    // 按指令类别校验 ifun，并标记后面有哪些字段。
    // flr 表示后面有寄存器字节，flc 表示后面有 8 字节 valC。
    pos++;
    switch(cpu->icode){
    case I_HALT:
        cpu->stat=cpu->ifun?INS:HLT;
        return;
    case I_NOP:
        if(cpu->ifun){ cpu->stat=INS; return; }
        break;
    case I_RRMOVQ:
        if(cpu->ifun>6){ cpu->stat=INS; return; }
        flr=1;
        break;
    case I_IRMOVQ:
        if(cpu->ifun){ cpu->stat=INS; return; }
        flr=flc=1;
        break;
    case I_RMMOVQ:
    case I_MRMOVQ:
        if(cpu->ifun){ cpu->stat=INS; return; }
        flr=flc=1;
        break;
    case I_ALU:
        if(cpu->ifun>3){ cpu->stat=INS; return; }
        flr=1;
        break;
    case I_JMP:
        if(cpu->ifun>6){ cpu->stat=INS; return; }
        flc=1;
        break;
    case I_CALL:
        if(cpu->ifun){ cpu->stat=INS; return; }
        flc=1;
        break;
    case I_RET:
        if(cpu->ifun){ cpu->stat=INS; return; }
        break;
    case I_PUSHQ:
    case I_POPQ:
        if(cpu->ifun){ cpu->stat=INS; return; }
        flr=1;
        break;
    default:
        cpu->stat=INS;
        return;
    }
    // 先给可选字段设默认值，再按标记读取。
    cpu->rA=cpu->rB=RNONE; cpu->valC=0;
    if(flr){
        // 读寄存器编号字节并检查编号格式。
        x=read_mem(cpu,pos,1);
        if(cpu->stat!=AOK) return;
        cpu->rA=x>>4; cpu->rB=x&15;
        pos++;
        switch(cpu->icode){
        case I_RRMOVQ:
        case I_RMMOVQ:
        case I_MRMOVQ:
        case I_ALU:
            if(cpu->rA==RNONE||cpu->rB==RNONE){ cpu->stat=INS; return; }
            break;
        case I_IRMOVQ:
            if(cpu->rA!=RNONE||cpu->rB==RNONE){ cpu->stat=INS; return; }
            break;
        case I_PUSHQ:
        case I_POPQ:
            if(cpu->rA==RNONE||cpu->rB!=RNONE){ cpu->stat=INS; return; }
            break;
        default:
            break;
        }
    }
    if(flc){
        // 读取指令携带的 8 字节字段 valC。
        cpu->valC=read_mem(cpu,pos,8);
        if(cpu->stat!=AOK) return;
        pos+=8;
    }
    // 记下顺序执行时下一条指令的地址。
    cpu->valP=pos;
}

void decode(CPU *cpu)
{
    /* TODO: 根据指令选择源寄存器，将读取的值写入 valA 和 valB。
       栈操作隐式使用 RSP，RNONE 对应的值为 0。 */
    int srcA=RNONE,srcB=RNONE;
    // 按指令类别选择 valA 的源寄存器编号。
    switch(cpu->icode){
    case I_RRMOVQ:
    case I_RMMOVQ:
    case I_ALU:
    case I_PUSHQ:
        srcA=cpu->rA;
        break;
    case I_POPQ:
    case I_RET:
        srcA=RSP;
        break;
    default:
        break;
    }
    // 按指令类别选择 valB 的源寄存器编号。
    switch(cpu->icode){
    case I_RMMOVQ:
    case I_MRMOVQ:
    case I_ALU:
        srcB=cpu->rB;
        break;
    case I_PUSHQ:
    case I_POPQ:
    case I_CALL:
    case I_RET:
        srcB=RSP;
        break;
    default:
        break;
    }
    // 把寄存器编号转换成实际数值，RNONE 对应 0。
    cpu->valA=(srcA==RNONE?0:cpu->reg[srcA]);
    cpu->valB=(srcB==RNONE?0:cpu->reg[srcB]);
    // call 和 跳转 暂存顺序后继位置 valP。
    if(cpu->icode==I_JMP||cpu->icode==I_CALL) cpu->valA=cpu->valP;
}

void execute(CPU *cpu)
{
    /* TODO: 选择 ALU 操作数并计算 valE。OPq 更新 ZF、SF、OF。
       条件传送和跳转使用 check_cond 计算 cnd。使用无符号运算实现 64 位回绕。 */
    uint64_t a=0,b=0,result=0;
    cpu->cnd=0;
    // 条件传送和条件跳转都根据旧条件码判断是否成立。 */
    if(cpu->icode==I_RRMOVQ||cpu->icode==I_JMP)
        cpu->cnd=check_cond(cpu,cpu->ifun);
    // 为每类指令选择 ALU 的两个输入。
    switch(cpu->icode){
    case I_RRMOVQ:
        a=cpu->valA;
        break;
    case I_IRMOVQ:
        a=cpu->valC;
        break;
    case I_RMMOVQ:
    case I_MRMOVQ:
        a=cpu->valC;
        b=cpu->valB;
        break;
    case I_ALU:
        a=cpu->valA;
        b=cpu->valB;
        break;
    case I_CALL:
    case I_PUSHQ:
        a=(uint64_t)-8;
        b=cpu->valB;
        break;
    case I_RET:
    case I_POPQ:
        a=8;
        b=cpu->valB;
        break;
    default:
        break;
    }
    // ALU 指令的 ifun 选择具体运算，其余指令都做加法。
    if(cpu->icode==I_ALU){
        switch(cpu->ifun){
        case 0: result=b+a; break;
        case 1: result=b-a; break;
        case 2: result=b&a; break;
        case 3: result=b^a; break;
        default: result=0; break;
        }
    }else{
        result=b+a;
    }
    cpu->valE=result;
    // OPq 操作时更新条件码。
    if(cpu->icode==I_ALU){
        cpu->zf=(result==0);
        cpu->sf=(int)(result>>63);
        int sgnA=(int)(a>>63);
        int sgnB=(int)(b>>63);
        int sgnR=(int)(result>>63);
        if(cpu->ifun==0)
            cpu->of=(sgnA==sgnB)&&(sgnR!=sgnA); // 同号结果异号
        else if(cpu->ifun==1)
            cpu->of=(sgnA!=sgnB)&&(sgnR==sgnA); // b-a ; a,b 异号 结果和 a 同号
        else
            cpu->of=0;
    }
}

void memory_stage(CPU *cpu)
{
    /* TODO: 根据指令访问内存。pushq 写入 valA，call 写入 valP。
       读取操作将结果写入 valM，使用 read_mem 和 write_mem 检查地址。 */
    cpu->valM = 0;
    switch(cpu->icode){
    // 存储和 push 都把 valA 写到 execute 算出的地址 valE。
    case I_RMMOVQ:
    case I_PUSHQ:
        write_mem(cpu,cpu->valE,8,cpu->valA);
        break;
    // 读取从 valE 指向的位置取一个 8 字节值。
    case I_MRMOVQ:
        cpu->valM=read_mem(cpu,cpu->valE,8);
        break;
    // pop 和 ret 从旧栈顶 valA 读取，valE 已经是加 8 后的新栈顶。
    case I_POPQ:
    case I_RET:
        cpu->valM=read_mem(cpu,cpu->valA,8);
        break;
    // call 把顺序执行位置 valP 保存为返回地址。
    case I_CALL:
        write_mem(cpu,cpu->valE,8,cpu->valP);
        break;
    default:
        break;
    }
}

void write_back(CPU *cpu)
{
    /* TODO: 选择 dstE、dstM 并写入寄存器。
       若两者均为 RSP，valM 应覆盖 valE。 */
    int dstE=RNONE,dstM=RNONE;
    // 选择 valE 要写入的寄存器。栈操作把新栈顶写回 RSP。
    switch(cpu->icode){
    case I_RRMOVQ:
        if(cpu->cnd) dstE=cpu->rB;
        break;
    case I_IRMOVQ:
    case I_ALU:
        dstE=cpu->rB;
        break;
    case I_PUSHQ:
    case I_POPQ:
    case I_CALL:
    case I_RET:
        dstE=RSP;
        break;
    default:
        break;
    }
    // mrmovq 和 popq 把从内存读出的 valM 写入 rA 指定的寄存器。
    if(cpu->icode==I_MRMOVQ||cpu->icode==I_POPQ) dstM=cpu->rA;
    // 要后写 valM，因为 popq %rsp 要最终保留弹出的值。
    if(dstE!=RNONE) cpu->reg[dstE]=cpu->valE;
    if(dstM!=RNONE) cpu->reg[dstM]=cpu->valM;
}

void update_pc(CPU *cpu)
{
    /* TODO: 按 call、条件跳转、ret 或顺序执行选择下一条指令的地址。 */
    // call 直接跳到函数入口，jXX 在条件成立时跳到目标地址。
    if(cpu->icode==I_CALL||(cpu->icode==I_JMP&&cpu->cnd))
        cpu->pc=cpu->valC;
    // ret 回到从栈顶读出的返回地址。
    else if(cpu->icode==I_RET)
        cpu->pc=cpu->valM;
    // 普通指令和条件不成立的跳转都顺序执行。
    else
        cpu->pc=cpu->valP;
}
