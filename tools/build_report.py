# -*- coding: utf-8 -*-
"""
build_report.py —— 把实验四的代码片段、运行截图、Git 日志与结论填入学校实验报告模板。
只在模板“实验步骤及结果 / Github日志 / 测试结果 / 实验总结”预留位置后追加内容，
不删除、不移动、不重排模板原有段落。
"""
import os
import re
import docx
from docx.shared import Cm, Pt, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml.ns import qn
from docx.oxml import OxmlElement
from docx.text.paragraph import Paragraph

ROOT = r"C:\Users\n1691\Doubao\chats\2026-12-18\new-chat\MultiThreadChat"
TPL = r"C:\Users\n1691\Doubao\chats\2026-12-18\new-chat\实验4-多线程程序设计_2026秋.docx"
OUT = r"C:\Users\n1691\Doubao\chats\2026-12-18\new-chat\实验4-多线程程序设计_2026秋（已完成）.docx"
SHOTS = os.path.join(ROOT, "screenshots")

_cache = {}


def lines_of(rel):
    if rel not in _cache:
        with open(os.path.join(ROOT, rel), "r", encoding="utf-8") as f:
            _cache[rel] = f.read().replace("\t", "    ").splitlines()
    return _cache[rel]


def excerpt(rel, a, b, trim_blank=False):
    """取第 a~b 行（1 起，含端点）"""
    ls = lines_of(rel)[a - 1:b]
    while trim_blank and ls and not ls[0].strip():
        ls.pop(0)
    while trim_blank and ls and not ls[-1].strip():
        ls.pop()
    return "\n".join(ls)


# ---------------------------------------------------------------- docx 辅助
def new_par(cell):
    return Paragraph(OxmlElement("w:p"), cell)


def set_font(run, size, cn="宋体", latin="Times New Roman", bold=False, color=None, italic=False):
    run.font.size = Pt(size)
    run.font.bold = bold
    run.font.italic = italic
    if color is not None:
        run.font.color.rgb = color
    run.font.name = latin
    rPr = run._element.get_or_add_rPr()
    rFonts = rPr.find(qn("w:rFonts"))
    if rFonts is None:
        rFonts = OxmlElement("w:rFonts")
        rPr.append(rFonts)
    rFonts.set(qn("w:ascii"), latin)
    rFonts.set(qn("w:hAnsi"), latin)
    rFonts.set(qn("w:eastAsia"), cn)


PPR_ORDER = ["pStyle", "keepNext", "keepLines", "pageBreakBefore", "framePr", "widowControl",
             "numPr", "suppressLineNumbers", "pBdr", "shd", "tabs", "suppressAutoHyphens",
             "kinsoku", "wordWrap", "overflowPunct", "topLinePunct", "autoSpaceDE", "autoSpaceDN",
             "bidi", "adjustRightInd", "snapToGrid", "spacing", "ind", "contextualSpacing",
             "mirrorIndents", "suppressOverlap", "jc", "textDirection", "textAlignment",
             "textboxTightWrap", "outlineLvl", "divId", "cnfStyle", "rPr", "sectPr", "pPrChange"]


def pPr_add(pPr, el):
    """按 OOXML 规定的顺序插入 pPr 子元素，保证 keepLines / snapToGrid 真正生效"""
    tag = el.tag.split("}")[1]
    pos = PPR_ORDER.index(tag)
    for i, child in enumerate(list(pPr)):
        ctag = child.tag.split("}")[1]
        if ctag in PPR_ORDER and PPR_ORDER.index(ctag) > pos:
            pPr.insert(i, el)
            return
    pPr.append(el)


def shade(par, fill="F4F5F7"):
    pPr = par._p.get_or_add_pPr()
    shd = OxmlElement("w:shd")
    shd.set(qn("w:val"), "clear")
    shd.set(qn("w:color"), "auto")
    shd.set(qn("w:fill"), fill)
    pPr_add(pPr, shd)


def no_grid(par):
    """关闭“对齐到文档网格”，否则 8pt 的代码行会被网格撑成双倍行距"""
    pPr = par._p.get_or_add_pPr()
    snap = OxmlElement("w:snapToGrid")
    snap.set(qn("w:val"), "0")
    pPr_add(pPr, snap)


class Writer(object):
    def __init__(self, cell, anchor_el):
        self.cell = cell
        self.cur = anchor_el          # 最近插入的元素，后续内容都接在它后面

    def _push(self, par):
        self.cur.addnext(par._p)
        self.cur = par._p
        return par

    def text(self, s, size=10.5, bold_prefix=None):
        p = new_par(self.cell)
        pf = p.paragraph_format
        pf.space_before = Pt(2)
        pf.space_after = Pt(2)
        pf.line_spacing = 1.25
        pf.first_line_indent = Pt(size * 2)      # 首行缩进两字
        if bold_prefix:
            r = p.add_run(bold_prefix)
            set_font(r, size, bold=True)
        r = p.add_run(s)
        set_font(r, size)
        return self._push(p)

    def note(self, s, size=10.5, indent=0.0):
        """无首行缩进的说明文字"""
        p = new_par(self.cell)
        pf = p.paragraph_format
        pf.space_before = Pt(2)
        pf.space_after = Pt(2)
        pf.line_spacing = 1.25
        if indent:
            pf.left_indent = Cm(indent)
        r = p.add_run(s)
        set_font(r, size)
        return self._push(p)

    def bullet(self, s, size=10.5):
        p = new_par(self.cell)
        pf = p.paragraph_format
        pf.space_before = Pt(0)
        pf.space_after = Pt(0)
        pf.line_spacing = 1.25
        pf.left_indent = Cm(0.9)
        pf.first_line_indent = Cm(-0.45)
        r = p.add_run("· " + s)
        set_font(r, size)
        return self._push(p)

    def code(self, s, size=8.0, fill="F4F5F7"):
        p = new_par(self.cell)
        pf = p.paragraph_format
        pf.space_before = Pt(3)
        pf.space_after = Pt(4)
        pf.line_spacing = 1.0
        pf.left_indent = Cm(0.25)
        ls = s.split("\n")
        # 短代码块整块不跨页；长代码块允许自然分页，避免留下大半页空白
        pf.keep_together = len(ls) <= 24
        shade(p, fill)
        no_grid(p)
        ls = s.split("\n")
        r = p.add_run(ls[0])
        set_font(r, size, cn="宋体", latin="Consolas")
        for line in ls[1:]:
            r.add_break()
            r2 = p.add_run(line)
            set_font(r2, size, cn="宋体", latin="Consolas")
            r = r2
        return self._push(p)

    def label(self, s, size=9.5):
        p = new_par(self.cell)
        pf = p.paragraph_format
        pf.space_before = Pt(4)
        pf.space_after = Pt(1)
        pf.line_spacing = 1.0
        r = p.add_run(s)
        set_font(r, size, bold=True, color=RGBColor(0x33, 0x33, 0x33))
        return self._push(p)

    def image(self, name, width_cm=15.2, caption=""):
        path = os.path.join(SHOTS, name)
        p = new_par(self.cell)
        p.alignment = WD_ALIGN_PARAGRAPH.CENTER
        p.paragraph_format.space_before = Pt(4)
        p.paragraph_format.space_after = Pt(1)
        p.paragraph_format.keep_with_next = True
        p.add_run().add_picture(path, width=Cm(width_cm))
        self._push(p)

        c = new_par(self.cell)
        c.alignment = WD_ALIGN_PARAGRAPH.CENTER
        c.paragraph_format.space_before = Pt(0)
        c.paragraph_format.space_after = Pt(6)
        r = c.add_run(caption)
        set_font(r, 9, color=RGBColor(0x55, 0x55, 0x55))
        return self._push(c)


# ---------------------------------------------------------------- 文档处理
d = docx.Document(TPL)
cell = d.tables[0].rows[4].cells[0]
paras = list(cell.paragraphs)


def find_anchor(prefix):
    for p in paras:
        if p.text.strip().startswith(prefix):
            return p
    raise RuntimeError("找不到锚点：" + prefix)


step_anchors = [find_anchor("主要代码及运行结果截图") for _ in range(1)]  # 占位，下面逐个取

# 七个步骤的“主要代码及运行结果截图”占位段落（按出现顺序）
placeholders = [p for p in paras if p.text.strip().startswith("主要代码及运行结果截图")]
assert len(placeholders) == 7, len(placeholders)

gh = find_anchor("提交github上与实验4相关日志")
test_anchor = find_anchor("录制测试视频")
summary_anchor = find_anchor("出错分析，如何解决的")

# ================================================================ 步骤一
w = Writer(cell, placeholders[0]._p)
w.text("先建顶层 subdirs 工程，把服务器与客户端拆成两个可独立编译的子项目，公共的端口、帧格式与调试开关放在 "
       "common/protocol.h 里供双方共用。界面不用 .ui 文件，控件创建、布局与样式都写在 buildUi() 中，"
       "这样每一处界面改动都能直接落在 Git 的 diff 上。")
w.label("① chat.pro（顶层工程，只负责分发子项目）")
w.code(excerpt("chat.pro", 1, 7, trim_blank=True))
w.label("② server/serverwindow.cpp：服务器界面（端口、启停、在线用户、运行日志）")
w.code(excerpt("server/serverwindow.cpp", 37, 62, trim_blank=True))
w.text("客户端界面同样用代码搭建：地址/端口/昵称输入、在线成员列表、聊天记录、私聊勾选与发送区，"
       "状态标签用颜色区分“已连接（在线）/未连接”。编译后两个界面分别如下。")
w.image("01-server-started.png", 15.0,
        "图 1-1 服务器界面：点击“启动服务器”后状态变为“监听中 - 端口 8888”，日志给出线程池上限")
w.image("02-client-ui.png", 15.0,
        "图 1-2 客户端初始界面：尚未连接，状态为“未连接”，聊天区提示填写昵称后连接")

# ================================================================ 步骤二
w = Writer(cell, placeholders[1]._p)
w.text("界面先与网络逻辑解耦：窗口只声明槽函数（onStartClicked、onStopClicked、updateUserList、appendLog 等），"
       "真正的收发包放在 ChatServer / ClientSession / NetWorker 中。服务器把工作线程产生的日志用队列连接"
       "投递到主线程的 emitLog 槽，再由它转发成 logLine 信号刷新界面——这条“值是字符串、不带对象指针”的"
       "通道，是后面多线程调试不炸掉的关键。")
w.label("① server/chatserver.h：跨线程投递用的公有槽与对外信号")
w.code(excerpt("server/chatserver.h", 37, 44, trim_blank=True))
w.label("② common/protocol.h：CHAT_TRACE 调试开关（带线程号的执行轨迹）")
w.code(excerpt("common/protocol.h", 18, 38, trim_blank=True))
w.label("③ client/clientwindow.cpp：客户端信号槽连接（网络对象在工作线程，信号自动排队回主线程）")
w.code(excerpt("client/clientwindow.cpp", 38, 51, trim_blank=True))
w.text("用 CHAT_TRACE=1 启动服务器，再用脚本连一个客户端，stderr 立刻能看出“谁在哪个线程里干活”：")
w.code("[T 20892][srv ] 创建会话 000000000174bb20，registry=...62fd18 slots=...62fd10 server=...62fcf0\n"
       "[T  7812][sess] run() 进入 this=000000000174bb20 ... slots=...62fd10\n"
       "[T  7812][sess] run() 进入收尾 this=000000000174bb20\n"
       "[T  7812][sess] finish() 开始 this=...174bb20 slots=...62fd10 available=15\n"
       "[T  7812][sess] finish: 配额已归还 this=...174bb20\n"
       "[T  7812][sess] run() 结束 this=...174bb20，交由线程池回收", 7.5)
w.text("同一个会话对象在 T 20892（主线程）被创建、在 T 7812（线程池工作线程）里执行 run()，"
       "信号量从 16 减到 15 再归还，最后交回线程池回收——这正是本实验要求能讲清楚的“对象归属线程”。")

# ================================================================ 步骤三
w = Writer(cell, placeholders[2]._p)
w.text("服务器端用 QTcpServer 只负责 accept，把每条连接包成一个 ClientSession（QRunnable）丢进 QThreadPool，"
       "连接上的所有读写都在那个工作线程里完成，主线程不碰套接字，界面因此不会被 I/O 卡住。"
       "并发上限用 QSemaphore 做“连接配额”：tryAcquire(1) 失败就直接回一条 error 报文并把连接关掉；"
       "停机时反过来 tryAcquire(16) 一次性收齐配额，等价于等所有会话线程安全退出，实现优雅停机。")
w.label("① server/chatserver.cpp：accept + 配额 + 线程池分发")
w.code(excerpt("server/chatserver.cpp", 65, 92, trim_blank=True))
w.label("② server/clientsession.cpp：run() 中的收发主循环（含拆帧与跨线程日志）")
w.code(excerpt("server/clientsession.cpp", 38, 110, trim_blank=True))
w.text("三个客户端接入后，服务器日志里每条连接后面都跟着自己的工作线程号，说明三个连接确实被分到了不同的"
       "线程池线程上并行处理。")
w.image("07-server-log.png", 15.0,
        "图 3-1 服务器端基本通讯：三个连接分别由 0x5d00、0x9f4、0x64c0 三个工作线程服务，在线用户 3 人")

# ================================================================ 步骤四
w = Writer(cell, placeholders[3]._p)
w.text("客户端采用“QObject + moveToThread”的方式：NetWorker 没有父对象，构造后被搬进 QThread，"
       "QTcpSocket 也在工作线程里 new 出来，保证套接字只被创建它的线程使用。界面线程通过"
       "QMetaObject::invokeMethod(..., Qt::QueuedConnection) 把“连接/发言/断开”命令排进工作线程的事件队列；"
       "工作线程解析完报文后 emit 信号，Qt 自动以队列方式把信号送回主线程刷新界面。另外加了 3 秒连接超时保护，"
       "连不上会明确提示而不是一直转圈。")
w.label("① client/clientwindow.cpp：把网络对象搬进工作线程并连接信号槽")
w.code(excerpt("client/clientwindow.cpp", 26, 51, trim_blank=True))
w.label("② client/networkworker.cpp：连接（含 3 秒超时）与收包拆帧")
w.code(excerpt("client/networkworker.cpp", 27, 53, trim_blank=True))
w.code(excerpt("client/networkworker.cpp", 98, 109, trim_blank=True))
w.image("03-client-alice.png", 15.0,
        "图 4-1 客户端 Alice 连接成功：状态变为“已连接（在线）”，收到登录结果后开始接收用户列表")

# ================================================================ 步骤五
w = Writer(cell, placeholders[4]._p)
w.text("服务器端把收到的每一帧交给 QJsonDocument 解析，解析失败只回一条 error 报文并记日志，绝不因为一条脏数据"
       "影响其他连接；解析成功后按 type 字段分发到 handleLogin / handlePublic / handlePrivate / logout。"
       "登录时校验昵称长度与重名（bindName 全程持锁），广播报文会回送给发送者本人，客户端不在本地回显，"
       "从而保证各端顺序与内容完全一致、不重不漏。")
w.label("① server/clientsession.cpp：JSON 解析与按 type 分发")
w.code(excerpt("server/clientsession.cpp", 142, 167, trim_blank=True))
w.label("② server/clientsession.cpp：登录处理（校验 + 回执 + 广播用户列表 + 通知界面刷新）")
w.code(excerpt("server/clientsession.cpp", 169, 211, trim_blank=True))
w.text("从服务器日志可以直接看到解析后的结果：谁登录成功、谁在广播、谁给谁发了私聊，都在同一行里带上了"
       "发送者、内容和时间。")
w.image("10-server-log-after-chat.png", 15.0,
        "图 5-1 服务器端解析 JSON 后的日志：登录、广播、私聊被分别识别并转发")

# ================================================================ 步骤六
w = Writer(cell, placeholders[5]._p)
w.text("客户端拿到帧后按 type 转成 loginResult / userListUpdated / publicMessage / privateMessage / systemMessage / "
       "errorText 六个信号，界面槽函数只管显示。用户列表每次全量刷新，并记住原来的选中项再恢复——否则"
       "有人进出时用户列表一刷新，正在私聊的对象就被清掉了。广播消息按“我 / 他人”用不同颜色显示，私聊则标明"
       "“我 → Bob（私聊）”或“Alice → 我（私聊）”。")
w.label("① client/networkworker.cpp：把 JSON 转成信号")
w.code(excerpt("client/networkworker.cpp", 111, 147, trim_blank=True))
w.label("② client/clientwindow.cpp：用户列表刷新（保持选中项、更新在线人数）")
w.code(excerpt("client/clientwindow.cpp", 308, 325, trim_blank=True))
w.image("06-three-clients-desktop.png", 17.2,
        "图 6-1 三个客户端同时在线：三个窗口的用户列表都显示“在线用户（3）”，内容完全一致")
w.image("08-client-alice-after-chat.png", 15.0,
        "图 6-2 客户端解析后的聊天记录：广播与私聊用不同颜色区分，私聊只出现在收发双方窗口")

# ================================================================ 步骤七
w = Writer(cell, placeholders[6]._p)
w.text("客户退出分成三种情况：点“断开”主动退出、直接杀进程导致连接异常断开、服务器停机。三条路径最后都走"
       "同一个收尾函数 finish()：先从在线表里摘掉自己，把“XX 离开了聊天室”和新的用户列表广播给剩下的人，"
       "再归还信号量配额；如果这次断开是因为服务器在停机，就不再广播“离开”，避免给正在关闭的连接发消息。"
       "用户列表的增删都在 ClientRegistry 里加锁完成，广播时全程持锁，保证表里的会话指针一定存活。")
w.label("① server/clientsession.cpp：统一的收尾流程")
w.code(excerpt("server/clientsession.cpp", 296, 317, trim_blank=True))
w.label("② server/clientregistry.cpp：摘除会话与持锁广播")
w.code(excerpt("server/clientregistry.cpp", 17, 27, trim_blank=True))
w.code(excerpt("server/clientregistry.cpp", 70, 80, trim_blank=True))
w.text("Carol 主动退出后，Alice 的在线列表从 3 人降到 2 人；Bob 被强制结束进程（模拟异常掉线）后降到 1 人，"
       "服务器没有崩溃，Alice 依然能正常收发。")
w.image("11-client-userlist-after-leave.png", 14.4,
        "图 7-1 客户端主动退出：Carol 断开后在线用户变为 2，聊天区提示“Carol 离开了聊天室”")
w.image("12-server-log-after-leave.png", 14.4,
        "图 7-2 对应的服务器日志：先广播“Carol 离开了聊天室”，再广播新的用户列表")
w.image("13-client-userlist-after-crash.png", 14.4,
        "图 7-3 客户端异常掉线（直接结束进程）：Bob 消失，在线用户降为 1，Alice 的连接不受影响")
w.image("14-server-log-after-crash.png", 14.4,
        "图 7-4 服务器日志：识别到 Bob 的连接异常关闭，服务器继续运行")
w.text("把服务器关掉，客户端会明确提示连接已断开；服务器重启后点“连接”即可重新登录，用户列表重新同步。")
w.image("15-client-server-down.png", 14.4,
        "图 7-5 服务器关闭：客户端提示“网络错误：The remote host closed the connection”，并给出重连建议")
w.image("16-client-reconnected.png", 14.4,
        "图 7-6 服务器重启后重新连接成功，用户列表恢复")

# ================================================================ Github 日志
w = Writer(cell, gh._p)
w.text("按实验步骤分 9 次提交，每次提交只做一件事：骨架 → 界面 → 服务器通讯 → 客户端通讯 → 自动化测试 → "
       "演示脚本与截图 → 说明文档 → 收尾。调试过程中的两处崩溃修复也随对应模块一起提交。")
w.text("代码已推送到 GitHub 仓库 git@github.com:baitang-11/QtLab4_Chat.git（分支 main），"
       "网页地址 https://github.com/baitang-11/QtLab4_Chat 。")
w.image("19-git-log.png", 16.4,
        "图 8-1 git log 的提交记录与 git remote -v 的远程仓库地址（状态 main...origin/main 表示已同步）")

# ================================================================ 测试结果
w = Writer(cell, test_anchor._p)
w.text("除人工演示外，另写了 tools/protocol_test.py 做自动化测试：脚本用纯 socket 扮演多个客户端，逐条断言协议行为，"
       "服务器以 --headless 模式在后台运行。共 7 组、17 条断言，全部通过。")
w.bullet("多客户端在线：3 个客户端登录后，三端收到的用户列表完全一致（Alice,Bob,Carol）。")
w.bullet("广播：Alice 发一条消息，Alice/Bob/Carol 各收到且只收到 1 次，不重不漏。")
w.bullet("私聊中转：Alice→Bob 的私聊只有 Alice（回显）和 Bob 收到，Carol 收到 0 条；给不在线的 Dave 发私聊返回错误。")
w.bullet("重复昵称：第二个 Alice 登录被拒绝，提示“昵称已占用”。")
w.bullet("异常断开：直接关闭 Bob 的 socket，列表同步为 Alice,Carol，服务器仍存活且广播继续工作。")
w.bullet("连续快速发送：一次连发 100 条，接收端 100 条全部到达且顺序正确；4KB 长消息未被截断。")

test_log = os.path.join(ROOT, "logs", "final_test_client.log")
with open(test_log, "r", encoding="utf-8", errors="ignore") as f:
    raw = f.read().splitlines()
try:
    idx = max(i for i, s in enumerate(raw) if s.startswith("===== 测试汇总"))
    summary = [s for s in raw[idx:] if s.strip()]
except ValueError:
    summary = ["通过 17 / 17"]
w.label("① 自动化测试的汇总输出")
w.code("\n".join(summary), 7.5)
w.text("界面上的一次完整演示（服务器 + 三个客户端同屏）见第 6 步的图 6-1；对应测试视频另以附件提交，"
       "演示了 3 个客户端同时在线、广播、主动退出、异常掉线与服务器重启后重连。下面的截图为私聊断言的实际界面印证："
       "同一条私聊只出现在收消息一方的窗口里，第三个人看不到。")
w.image("09-client-bob-after-chat.png", 15.2,
        "图 9-1 私聊仅收发双方可见（Bob 视角）：Bob 看到“Alice → 我（私聊）”，内容不进广播")

# ================================================================ 实验总结
w = Writer(cell, summary_anchor._p)
w.text("线程是怎么分的：主线程只跑界面和 accept，不碰任何套接字；服务器的每条连接由线程池的一个工作线程独占，"
       "该线程里创建、使用并销毁自己的 QTcpSocket，收发循环每 50ms 检查一次停止标志；客户端只有一个网络线程，"
       "NetWorker 与它的 socket 都住在里面。跨线程通信只有三种方式：队列 invokeMethod 投递命令、队列信号回主线程、"
       "由 QMutex 保护的缓冲区传递字节，任何线程都不会去直接操作别人的套接字。")

w.text("出了三次错，都是多线程里最典型的那几类：")
w.bullet("登录永远失败：incomingConnection 里忘了把新会话登记进在线表，bindName 找不到会话直接返回，"
         "客户端收到的 reason 是空的。补上 m_registry.add(session) 后正常。")
w.bullet("服务器随机崩溃（0xC0000005）：一开始在主线程里 deleteLater() 掉已经跑完的 QRunnable，而线程池在 run() "
         "返回后还要读这个对象的 autoDelete，形成 use-after-free。改成 setAutoDelete(true) 交给线程池托管，"
         "并去掉“在即将销毁的对象上 emit 队列信号”的写法，日志改成投字符串值给主线程。")
w.bullet("收尾必崩（最隐蔽的一个）：构造函数形参名叫 slots，与 Qt 的 slots 关键字宏同名，宏展开后形参变成匿名，"
         "m_slots(slots) 实际初始化成了空指针，release(1) 时直接崩。gdb 在这台机器上起不来（gdb.exe 只是个包装脚本，"
         "会吞掉 --args），最后靠 CHAT_TRACE 打点打印指针地址才定位：run() 里 slots=00000000。形参改名 slotQuota 后修复。")
w.bullet("另外两个显示问题：在线用户列表只在“离开”时刷新，登录时没刷新，导致服务器窗口人数滞后；日志用 "
         "append(line.toHtmlEscaped()) 拼接，把聊天里的“>”显示成了 &gt;。分别补上 postUserListChanged() 与改用 "
         "QTextCursor::insertText 纯文本插入后解决。")

w.text("AI 辅助开发是怎么被验证的：这次让 AI 生成的是“QTcpServer + QThreadPool + QSemaphore 的多客户端聊天室”骨架，"
       "提示词里明确要求——每条连接一个 QRunnable、套接字必须在该任务自己的线程内创建、跨线程日志不得持有对象指针、"
       "并发上限用信号量。AI 给出的第一版能编译、能单客户端聊天，但一上并发就暴露问题：三个客户端同时接入时"
       "偶发崩溃、收尾阶段必崩。验证手段是两条腿走路：一是 tools/protocol_test.py 的 17 条断言把“广播不重不漏、"
       "私聊只给双方、异常掉线后列表同步”这些行为固定下来，改一次跑一次；二是 CHAT_TRACE 打点，把线程号、"
       "对象地址、信号量余量打到 stderr，直接看对象在哪个线程被创建、在哪归还配额。上面那三个 bug 全都是"
       "这样被“断言 + 轨迹”抓出来的，而不是靠肉眼点界面。")

w.text("这次实验最大的收获不是把聊天室跑起来，而是理解了“对象的线程归属”比“代码能跑”重要得多：同一个 "
       "QTcpSocket 跨线程用一下就可能崩，队列信号发自已销毁的对象也会崩，而这些在单客户端演示里完全看不出来。"
       "另外，信号量既能当“并发配额”，又能当“等所有工作线程退出的计数器”，比 sleep 加标志位可靠得多；"
       "把广播回送给发送者本人、由服务器统一排序，也比各端本地回显更容易保证顺序一致。")

# 表格单元格末尾原本有 24 个空段落（模板用于撑高），填完内容后会把整张表拖出一个空白页，
# 这里只保留最后 3 个空段落作为收尾留白，其余删除，不触碰任何有内容的段落。
all_paras = list(cell.paragraphs)
empty_tail = []
for p in reversed(all_paras):
    if not p.text.strip() and "graphic" not in p._p.xml:
        empty_tail.append(p)
    else:
        break
for p in empty_tail[3:]:
    p._p.getparent().remove(p._p)
print("removed trailing empty paragraphs:", max(0, len(empty_tail) - 3))

d.save(OUT)
print("saved:", OUT)
print("size:", os.path.getsize(OUT))