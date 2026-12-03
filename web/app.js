(() => {
  "use strict";

  // ===================== Constants =====================
  const XQ_START_FEN =
    "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1";

  const XQ_CHARS = {
    K: "帥", A: "仕", B: "相", E: "相", N: "傌", H: "傌", R: "俥", C: "炮", P: "兵",
    k: "將", a: "士", b: "象", e: "象", n: "馬", h: "馬", r: "車", c: "砲", p: "卒",
  };
  const RED_FILES = ["九", "八", "七", "六", "五", "四", "三", "二", "一"];
  const BLK_FILES = ["1", "2", "3", "4", "5", "6", "7", "8", "9"];

  const TAG_MAP = {
    book: ["开局库", "book"],
    "win-1": ["一步必胜", "win"],
    "win-3": ["活四/双四必胜", "win"],
    VCF: ["连冲四必胜 (VCF)", "win"],
    VCT: ["连续威胁必胜 (VCT)", "win"],
    "def-VCF": ["化解对手连冲四", "warn"],
    "forced-win": ["已算清必胜", "win"],
    "forced-block": ["唯一必防", "warn"],
    "forced-loss": ["对手已双杀", "warn"],
    mate: ["已算清绝杀", "win"],
    mated: ["面临绝杀", "warn"],
    "only-move": ["唯一合法步", "warn"],
    external: ["Pikafish NNUE", "win"],
    search: ["深度搜索", "search"],
    gameover: ["对局结束", ""],
  };

  // ===================== Web Audio (Wood Click) =====================
  let audioCtx = null;
  function playClick(type = "move") {
    if (!state.soundOn) return;
    try {
      if (!audioCtx) {
        const AC = window.AudioContext || window.webkitAudioContext;
        if (!AC) return;
        audioCtx = new AC();
      }
      if (audioCtx.state === "suspended") audioCtx.resume();
      const now = audioCtx.currentTime;
      const osc = audioCtx.createOscillator();
      const gain = audioCtx.createGain();
      if (type === "capture" || type === "check") {
        osc.type = "triangle";
        osc.frequency.setValueAtTime(type === "check" ? 520 : 290, now);
        osc.frequency.exponentialRampToValueAtTime(85, now + 0.11);
        gain.gain.setValueAtTime(0.24, now);
        gain.gain.exponentialRampToValueAtTime(0.001, now + 0.12);
      } else if (type === "win") {
        osc.type = "sine";
        osc.frequency.setValueAtTime(523.25, now);
        osc.frequency.setValueAtTime(659.25, now + 0.09);
        osc.frequency.setValueAtTime(783.99, now + 0.18);
        gain.gain.setValueAtTime(0.16, now);
        gain.gain.exponentialRampToValueAtTime(0.001, now + 0.36);
      } else {
        osc.type = "triangle";
        osc.frequency.setValueAtTime(220, now);
        osc.frequency.exponentialRampToValueAtTime(75, now + 0.075);
        gain.gain.setValueAtTime(0.18, now);
        gain.gain.exponentialRampToValueAtTime(0.001, now + 0.08);
      }
      osc.connect(gain);
      gain.connect(audioCtx.destination);
      osc.start(now);
      osc.stop(now + (type === "win" ? 0.38 : 0.13));
    } catch (_) {}
  }

  // ===================== Global App State =====================
  const state = {
    game: "xiangqi", // 'xiangqi' | 'gomoku' | 'checkers'
    mode: "vs-ai", // 'vs-ai' | 'analysis'
    firstPlayer: "human", // 'human' | 'ai'
    timeMs: 3000,
    soundOn: true,
    showCoords: true,
    thinking: false,
    reqToken: 0,
    externalXiangqi: null,

    // Per-game persistent states
    xq: {
      board: [], // 10x9 array of char or ''
      side: 0, // 0=red, 1=black
      fen: XQ_START_FEN,
      moves: [], // array of {uci, from, to, cn, fenBefore, fenAfter, side}
      legalMoves: [],
      inCheck: false,
      status: 0, // 0 ongoing, 1 red win, 2 black win, 3 draw
      selected: null, // [r, c]
      flipped: false,
      lastMove: null, // {from:[r,c], to:[r,c], isAi:bool}
      hintMove: null, // {from:[r,c], to:[r,c]}
      lastRec: null,
    },

    gm: {
      board: new Array(225).fill(0), // 0 empty, 1 black, 2 white
      side: 1, // 1=black, 2=white
      renju: false,
      winner: 0,
      winLine: [],
      forbidden: [], // [[r,c],...]
      moves: [], // [{r,c,side,coord}]
      hover: null, // [r,c]
      flipped: false,
      lastMove: null, // {r,c,isAi}
      hintMove: null, // {r,c}
      lastRec: null,
    },

    ck: {
      holes: [], // from /api/status
      byId: {},
      board: new Array(121).fill(0), // 0 empty, 1 red, 2 blue
      side: 1, // 1=red (bottom->top), 2=blue (top->bottom)
      longJump: false,
      winner: 0,
      moves: [], // [{from,to,path,side,label}]
      selected: -1,
      legalTargets: [], // [{to, path}]
      hoverHole: -1,
      flipped: false,
      lastMove: null, // {from,to,path,isAi}
      hintMove: null, // {from,to,path}
      lastRec: null,
    },
  };

  // ===================== DOM References =====================
  const canvas = document.getElementById("boardCanvas");
  const ctx = canvas.getContext("2d");
  const canvasFrame = document.getElementById("canvasFrame");

  const elEngineStatus = document.getElementById("engineStatus");
  const elTurnDot = document.getElementById("turnDot");
  const elTurnText = document.getElementById("turnText");
  const elBoardHint = document.getElementById("boardHint");
  const elThinkingBadge = document.getElementById("thinkingBadge");
  const elThinkingLabel = document.getElementById("thinkingLabel");

  const elRecTag = document.getElementById("recTag");
  const elRecMove = document.getElementById("recMove");
  const elRecSub = document.getElementById("recSub");
  const elEvalLeft = document.getElementById("evalLeftLabel");
  const elEvalRight = document.getElementById("evalRightLabel");
  const elEvalScore = document.getElementById("evalScoreText");
  const elEvalFill = document.getElementById("evalFill");
  const elStatDepth = document.getElementById("statDepth");
  const elStatNodes = document.getElementById("statNodes");
  const elStatSpeed = document.getElementById("statSpeed");
  const elPvSeq = document.getElementById("pvSeq");

  const elMoveCount = document.getElementById("moveCount");
  const elMoveList = document.getElementById("moveList");

  const elBtnThink = document.getElementById("btnThink");
  const elBtnUndo1 = document.getElementById("btnUndo1");
  const elBtnUndo2 = document.getElementById("btnUndo2");
  const elBtnFlip = document.getElementById("btnFlip");
  const elBtnReset = document.getElementById("btnReset");
  const elBtnSound = document.getElementById("btnSound");
  const elBtnCoords = document.getElementById("btnCoords");
  const elBtnSideHuman = document.getElementById("btnSideHuman");
  const elBtnSideAi = document.getElementById("btnSideAi");
  const elSideRow = document.getElementById("sideRow");

  const elRuleXq = document.getElementById("ruleXiangqiRow");
  const elRuleGm = document.getElementById("ruleGomokuRow");
  const elRuleCk = document.getElementById("ruleCheckersRow");
  const elXqEngineBadge = document.getElementById("xqEngineBadge");

  // Layout cache for hit testing
  let layout = {};

  // ===================== API Helper =====================
  async function apiPost(url, payload) {
    const resp = await fetch(url, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(payload || {}),
    });
    if (!resp.ok) throw new Error(`HTTP ${resp.status}`);
    const data = await resp.json();
    if (!data.ok) throw new Error(data.error || "Engine error");
    return data;
  }

  function setThinking(on, label = "AI 深度推演中...") {
    state.thinking = on;
    elThinkingBadge.classList.toggle("hidden", !on);
    elThinkingLabel.textContent = label;
    elBtnThink.disabled = on;
  }

  function formatNodes(n) {
    if (!n && n !== 0) return "—";
    if (n >= 1e6) return (n / 1e6).toFixed(2) + "M";
    if (n >= 1e3) return (n / 1e3).toFixed(1) + "K";
    return String(n);
  }

  // ===================== FEN Helpers (Xiangqi) =====================
  function parseFen(fen) {
    const [placement, turn] = fen.trim().split(/\s+/);
    const rows = placement.split("/");
    const board = [];
    for (let r = 0; r < 10; r++) {
      const row = new Array(9).fill("");
      let c = 0;
      for (const ch of rows[r] || "") {
        if (ch >= "1" && ch <= "9") c += parseInt(ch, 10);
        else if (c < 9) row[c++] = ch;
      }
      board.push(row);
    }
    return { board, side: turn === "b" ? 1 : 0 };
  }

  function buildFen(board, side) {
    const parts = [];
    for (let r = 0; r < 10; r++) {
      let s = "";
      let empty = 0;
      for (let c = 0; c < 9; c++) {
        const ch = board[r][c];
        if (!ch) empty++;
        else {
          if (empty > 0) {
            s += empty;
            empty = 0;
          }
          s += ch;
        }
      }
      if (empty > 0) s += empty;
      parts.push(s);
    }
    return `${parts.join("/")} ${side === 1 ? "b" : "w"} - - 0 1`;
  }

  function isRedPiece(ch) {
    return ch && ch >= "A" && ch <= "Z";
  }

  // ===================== Gomoku Helpers =====================
  function gmCoord(r, c) {
    return String.fromCharCode(65 + c) + String(15 - r);
  }

  function findGomokuWinLine(board, renju) {
    const dirs = [[0, 1], [1, 0], [1, 1], [1, -1]];
    for (let r = 0; r < 15; r++) {
      for (let c = 0; c < 15; c++) {
        const p = board[r * 15 + c];
        if (!p) continue;
        for (const [dr, dc] of dirs) {
          const pr = r - dr, pc = c - dc;
          if (pr >= 0 && pr < 15 && pc >= 0 && pc < 15 && board[pr * 15 + pc] === p) continue;
          const cells = [];
          let cr = r, cc = c;
          while (cr >= 0 && cr < 15 && cc >= 0 && cc < 15 && board[cr * 15 + cc] === p) {
            cells.push([cr, cc]);
            cr += dr;
            cc += dc;
          }
          if (renju && p === 1) {
            if (cells.length === 5) return { winner: 1, line: cells };
            if (cells.length >= 6) return { winner: 2, line: cells };
          } else if (cells.length >= 5) {
            return { winner: p, line: cells };
          }
        }
      }
    }
    if (board.every((v) => v !== 0)) return { winner: 3, line: [] };
    return { winner: 0, line: [] };
  }

  // ===================== Checkers Helpers =====================
  function initCheckersBoard() {
    const b = new Array(121).fill(0);
    for (const h of state.ck.holes) {
      if (h.zone === "red") b[h.id] = 1;
      else if (h.zone === "blue") b[h.id] = 2;
    }
    return b;
  }

  function checkCheckersWinner(board) {
    let redOk = true, blueOk = true;
    for (const h of state.ck.holes) {
      if (h.zone === "blue" && board[h.id] !== 1) redOk = false;
      if (h.zone === "red" && board[h.id] !== 2) blueOk = false;
    }
    if (redOk) return 1;
    if (blueOk) return 2;
    return 0;
  }

  // ===================== Game Lifecycle =====================
  async function resetXiangqi(autoTriggerAi = true) {
    const token = ++state.reqToken;
    setThinking(false);
    const xq = state.xq;
    const parsed = parseFen(XQ_START_FEN);
    xq.board = parsed.board;
    xq.side = 0;
    xq.fen = XQ_START_FEN;
    xq.moves = [];
    xq.selected = null;
    xq.lastMove = null;
    xq.hintMove = null;
    xq.lastRec = null;
    xq.inCheck = false;
    xq.status = 0;

    try {
      await apiPost("/api/clear_tt", { game: "xiangqi" });
      const leg = await apiPost("/api/xiangqi/legal", { fen: xq.fen });
      if (token !== state.reqToken) return;
      xq.legalMoves = leg.moves;
      xq.inCheck = leg.in_check;
      xq.status = leg.status;
    } catch (e) {
      showError(e.message);
    }
    updateUI();
    render();
    if (autoTriggerAi && state.game === "xiangqi" && state.mode === "vs-ai" && state.firstPlayer === "ai") {
      runAiSearch(true);
    }
  }

  async function resetGomoku(autoTriggerAi = true) {
    const token = ++state.reqToken;
    setThinking(false);
    const gm = state.gm;
    gm.board = new Array(225).fill(0);
    gm.side = 1;
    gm.winner = 0;
    gm.winLine = [];
    gm.forbidden = [];
    gm.moves = [];
    gm.lastMove = null;
    gm.hintMove = null;
    gm.lastRec = null;
    try {
      await apiPost("/api/clear_tt", { game: "gomoku" });
      if (token !== state.reqToken) return;
    } catch (_) {}
    updateUI();
    render();
    if (autoTriggerAi && state.game === "gomoku" && state.mode === "vs-ai" && state.firstPlayer === "ai") {
      runAiSearch(true);
    }
  }

  async function resetCheckers(autoTriggerAi = true) {
    const token = ++state.reqToken;
    setThinking(false);
    const ck = state.ck;
    ck.board = initCheckersBoard();
    ck.side = 1;
    ck.winner = 0;
    ck.moves = [];
    ck.selected = -1;
    ck.legalTargets = [];
    ck.lastMove = null;
    ck.hintMove = null;
    ck.lastRec = null;
    try {
      await apiPost("/api/clear_tt", { game: "checkers" });
      if (token !== state.reqToken) return;
    } catch (_) {}
    updateUI();
    render();
    if (autoTriggerAi && state.game === "checkers" && state.mode === "vs-ai" && state.firstPlayer === "ai") {
      runAiSearch(true);
    }
  }

  function isAiTurn() {
    if (state.mode !== "vs-ai") return false;
    const aiSideIsFirst = state.firstPlayer === "ai";
    if (state.game === "xiangqi") return state.xq.side === (aiSideIsFirst ? 0 : 1);
    if (state.game === "gomoku") return state.gm.side === (aiSideIsFirst ? 1 : 2);
    return state.ck.side === (aiSideIsFirst ? 1 : 2);
  }

  // ===================== Execute Moves =====================
  async function applyXiangqiMove(moveObj, isAi) {
    const token = ++state.reqToken;
    const xq = state.xq;
    const [fr, fc] = moveObj.from;
    const [tr, tc] = moveObj.to;
    const captured = xq.board[tr][tc] !== "";
    const fenBefore = xq.fen;
    const movingSide = xq.side;

    xq.board[tr][tc] = xq.board[fr][fc];
    xq.board[fr][fc] = "";
    xq.side ^= 1;
    xq.fen = buildFen(xq.board, xq.side);
    xq.selected = null;
    xq.hintMove = null;
    xq.lastMove = { from: [fr, fc], to: [tr, tc], isAi };
    xq.moves.push({
      uci: moveObj.uci,
      from: [fr, fc],
      to: [tr, tc],
      cn: moveObj.cn || moveObj.uci,
      fenBefore,
      fenAfter: xq.fen,
      side: movingSide,
    });

    const leg = await apiPost("/api/xiangqi/legal", { fen: xq.fen });
    if (token !== state.reqToken) return;
    xq.legalMoves = leg.moves;
    xq.inCheck = leg.in_check;
    xq.status = leg.status;

    if (xq.status !== 0) playClick("win");
    else if (xq.inCheck) playClick("check");
    else if (captured) playClick("capture");
    else playClick("move");

    updateUI();
    render();

    if (xq.status === 0 && !isAi && state.mode === "vs-ai" && isAiTurn()) {
      runAiSearch(true);
    }
  }

  async function applyGomokuMove(r, c, isAi) {
    const token = ++state.reqToken;
    const gm = state.gm;
    if (gm.winner !== 0 || gm.board[r * 15 + c] !== 0) return;

    // Under Renju rules, block human Black from placing on a forbidden intersection
    if (!isAi && gm.renju && gm.side === 1) {
      if (gm.forbidden.some(([fr, fc]) => fr === r && fc === c)) {
        elBoardHint.textContent = `⚠ ${gmCoord(r, c)} 是黑棋禁手点（三三/四四/长连），请换点！`;
        return;
      }
    }

    const movingSide = gm.side;
    gm.board[r * 15 + c] = movingSide;
    gm.side = 3 - movingSide;
    gm.hintMove = null;
    gm.lastMove = { r, c, isAi };
    gm.moves.push({ r, c, side: movingSide, coord: gmCoord(r, c) });

    const res = findGomokuWinLine(gm.board, gm.renju);
    gm.winner = res.winner;
    gm.winLine = res.line;

    if (gm.winner === 0 && gm.renju) {
      try {
        const info = await apiPost("/api/gomoku/info", {
          board: gm.board.join(""),
          renju: true,
        });
        if (token !== state.reqToken) return;
        gm.forbidden = info.forbidden || [];
      } catch (_) {}
    } else {
      gm.forbidden = [];
    }

    playClick(gm.winner ? "win" : "move");
    updateUI();
    render();

    if (gm.winner === 0 && !isAi && state.mode === "vs-ai" && isAiTurn()) {
      runAiSearch(true);
    }
  }

  async function applyCheckersMove(from, to, path, isAi) {
    const ck = state.ck;
    if (ck.winner !== 0) return;
    const movingSide = ck.side;
    const fullPath = path && path.length >= 2 ? path : [from, to];
    ck.board[to] = ck.board[from];
    ck.board[from] = 0;
    ck.side = 3 - movingSide;
    ck.selected = -1;
    ck.legalTargets = [];
    ck.hintMove = null;
    ck.lastMove = { from, to, path: fullPath, isAi };

    const hops = fullPath.length - 1;
    const fl = ck.byId[from]?.label || String(from);
    const tl = ck.byId[to]?.label || String(to);
    ck.moves.push({
      from,
      to,
      path: fullPath,
      side: movingSide,
      label: hops > 1 ? `${fl}→${tl} (${hops}连跳)` : `${fl}→${tl}`,
    });

    ck.winner = checkCheckersWinner(ck.board);
    playClick(ck.winner ? "win" : hops > 1 ? "capture" : "move");
    updateUI();
    render();

    if (ck.winner === 0 && !isAi && state.mode === "vs-ai" && isAiTurn()) {
      runAiSearch(true);
    }
  }

  // ===================== AI Search =====================
  async function runAiSearch(autoApply) {
    if (state.thinking) return;
    const game = state.game;
    const token = ++state.reqToken;

    if (game === "xiangqi" && state.xq.status !== 0) return;
    if (game === "gomoku" && state.gm.winner !== 0) return;
    if (game === "checkers" && state.ck.winner !== 0) return;

    setThinking(true, `AI 正在计算最佳步 (${(state.timeMs / 1000).toFixed(0)}s)...`);

    try {
      if (game === "xiangqi") {
        const xq = state.xq;
        const movingSide = xq.side;
        const res = await apiPost("/api/xiangqi/search", {
          fen: xq.fen,
          moves: xq.moves.map((m) => m.uci),
          time_ms: state.timeMs,
          use_external: true,
        });
        if (token !== state.reqToken) return;
        setThinking(false);
        if (!res.from || !res.to) {
          updateUI();
          return;
        }
        // Normalize score to first-player (RED) perspective for eval bar
        const redScore = movingSide === 0 ? res.score : -res.score;
        xq.lastRec = {
          moveText: res.cn || res.uci,
          subText: `${movingSide === 0 ? "红方" : "黑方"} · 坐标 ${res.uci.toUpperCase()}${res.engine ? " · " + res.engine : ""}`,
          tag: res.tag,
          scoreForFirst: redScore,
          sideScore: res.score,
          movingSide,
          depth: res.depth,
          seldepth: res.seldepth || 0,
          nodes: res.nodes,
          elapsedMs: res.elapsed_ms,
          pvText: (res.pv_cn && res.pv_cn.length ? res.pv_cn : res.pv || []).join("  "),
          isMate: Math.abs(res.score) >= 29800,
          matePlies: Math.max(1, 30000 - Math.abs(res.score)),
        };
        if (autoApply) {
          await applyXiangqiMove(res, true);
        } else {
          xq.hintMove = { from: res.from, to: res.to };
          updateUI();
          render();
        }
      } else if (game === "gomoku") {
        const gm = state.gm;
        const movingSide = gm.side;
        const res = await apiPost("/api/gomoku/search", {
          board: gm.board.join(""),
          side: movingSide,
          renju: gm.renju,
          time_ms: state.timeMs,
        });
        if (token !== state.reqToken) return;
        setThinking(false);
        if (res.r < 0 || res.c < 0) {
          updateUI();
          return;
        }
        const blkScore = movingSide === 1 ? res.score : -res.score;
        gm.lastRec = {
          moveText: `${res.coord}`,
          subText: `${movingSide === 1 ? "黑棋" : "白棋"} · 第 ${res.r + 1} 行（从上数）第 ${res.c + 1} 列`,
          tag: res.tag,
          scoreForFirst: blkScore,
          sideScore: res.score,
          movingSide,
          depth: res.depth,
          seldepth: res.seldepth || 0,
          nodes: res.nodes,
          elapsedMs: res.elapsed_ms,
          pvText: (res.pv_coords || []).join(" → "),
          isMate: Math.abs(res.score) >= 49000000,
          matePlies: Math.max(1, 50000000 - Math.abs(res.score)),
        };
        if (autoApply) {
          await applyGomokuMove(res.r, res.c, true);
        } else {
          gm.hintMove = { r: res.r, c: res.c };
          updateUI();
          render();
        }
      } else if (game === "checkers") {
        const ck = state.ck;
        const movingSide = ck.side;
        // Pass AI's own last move to prevent immediate back-and-forth oscillation
        let prevFrom = -1, prevTo = -1;
        for (let i = ck.moves.length - 1; i >= 0; i--) {
          if (ck.moves[i].side === movingSide) {
            prevFrom = ck.moves[i].from;
            prevTo = ck.moves[i].to;
            break;
          }
        }
        const res = await apiPost("/api/checkers/search", {
          board: ck.board.join(""),
          side: movingSide,
          long_jump: ck.longJump,
          time_ms: state.timeMs,
          prev_from: prevFrom,
          prev_to: prevTo,
        });
        if (token !== state.reqToken) return;
        setThinking(false);
        if (res.from < 0 || res.to < 0) {
          updateUI();
          return;
        }
        const hops = Math.max(1, (res.path?.length || 2) - 1);
        const redScore = movingSide === 1 ? res.score : -res.score;
        const pathDesc =
          hops > 1 && res.path_labels
            ? `路线(${hops}连跳)：${res.path_labels.join(" → ")}`
            : `${movingSide === 1 ? "红方" : "蓝方"} · 移动 1 步`;
        ck.lastRec = {
          moveText: `${res.from_label} → ${res.to_label}`,
          subText: pathDesc,
          tag: res.tag,
          scoreForFirst: redScore,
          sideScore: res.score,
          movingSide,
          depth: res.depth,
          seldepth: res.seldepth || 0,
          nodes: res.nodes,
          elapsedMs: res.elapsed_ms,
          pvText: (res.pv || []).map((p) => p.text).join("  |  "),
          isMate: Math.abs(res.score) >= 4900000,
          matePlies: Math.max(1, 5000000 - Math.abs(res.score)),
        };
        if (autoApply) {
          await applyCheckersMove(res.from, res.to, res.path, true);
        } else {
          ck.hintMove = { from: res.from, to: res.to, path: res.path };
          updateUI();
          render();
        }
      }
    } catch (e) {
      if (token !== state.reqToken) return;
      setThinking(false);
      showError("计算出错：" + e.message);
    }
  }

  // ===================== Undo =====================
  async function undoMoves(count) {
    const token = ++state.reqToken;
    setThinking(false);
    if (state.game === "xiangqi") {
      const xq = state.xq;
      const n = Math.min(count, xq.moves.length);
      if (n === 0) return;
      for (let i = 0; i < n; i++) xq.moves.pop();
      xq.fen = xq.moves.length ? xq.moves[xq.moves.length - 1].fenAfter : XQ_START_FEN;
      const parsed = parseFen(xq.fen);
      xq.board = parsed.board;
      xq.side = parsed.side;
      xq.selected = null;
      xq.hintMove = null;
      xq.lastRec = null;
      const lm = xq.moves[xq.moves.length - 1];
      xq.lastMove = lm ? { from: lm.from, to: lm.to, isAi: false } : null;
      const leg = await apiPost("/api/xiangqi/legal", { fen: xq.fen });
      if (token !== state.reqToken) return;
      xq.legalMoves = leg.moves;
      xq.inCheck = leg.in_check;
      xq.status = leg.status;
    } else if (state.game === "gomoku") {
      const gm = state.gm;
      const n = Math.min(count, gm.moves.length);
      if (n === 0) return;
      for (let i = 0; i < n; i++) {
        const mv = gm.moves.pop();
        gm.board[mv.r * 15 + mv.c] = 0;
        gm.side = mv.side;
      }
      gm.winner = 0;
      gm.winLine = [];
      gm.hintMove = null;
      gm.lastRec = null;
      const lm = gm.moves[gm.moves.length - 1];
      gm.lastMove = lm ? { r: lm.r, c: lm.c, isAi: false } : null;
      if (gm.renju) {
        try {
          const info = await apiPost("/api/gomoku/info", {
            board: gm.board.join(""),
            renju: true,
          });
          if (token !== state.reqToken) return;
          gm.forbidden = info.forbidden || [];
        } catch (_) {}
      }
    } else if (state.game === "checkers") {
      const ck = state.ck;
      const n = Math.min(count, ck.moves.length);
      if (n === 0) return;
      for (let i = 0; i < n; i++) {
        const mv = ck.moves.pop();
        ck.board[mv.from] = mv.side;
        ck.board[mv.to] = 0;
        ck.side = mv.side;
      }
      ck.winner = 0;
      ck.selected = -1;
      ck.legalTargets = [];
      ck.hintMove = null;
      ck.lastRec = null;
      const lm = ck.moves[ck.moves.length - 1];
      ck.lastMove = lm ? { from: lm.from, to: lm.to, path: lm.path, isAi: false } : null;
    }
    updateUI();
    render();
  }

  function showError(msg) {
    elBoardHint.textContent = "⚠ " + msg;
  }

  // ===================== UI Sync =====================
  function updateUI() {
    const g = state.game;

    // Tabs & game-specific rules
    document.querySelectorAll(".tab-btn").forEach((b) => {
      const active = b.dataset.game === g;
      b.classList.toggle("active", active);
      b.setAttribute("aria-selected", active ? "true" : "false");
    });
    elRuleXq.classList.toggle("hidden", g !== "xiangqi");
    elRuleGm.classList.toggle("hidden", g !== "gomoku");
    elRuleCk.classList.toggle("hidden", g !== "checkers");
    elSideRow.classList.toggle("hidden", state.mode === "analysis");

    // Button labels for side choice
    if (g === "xiangqi") {
      elBtnSideHuman.textContent = "我执红先";
      elBtnSideAi.textContent = "AI 执红先";
      elEvalLeft.textContent = "红方";
      elEvalRight.textContent = "黑方";
    } else if (g === "gomoku") {
      elBtnSideHuman.textContent = "我执黑先";
      elBtnSideAi.textContent = "AI 执黑先";
      elEvalLeft.textContent = "黑棋";
      elEvalRight.textContent = "白棋";
    } else {
      elBtnSideHuman.textContent = "我执红先";
      elBtnSideAi.textContent = "AI 执红先";
      elEvalLeft.textContent = "红方(下→上)";
      elEvalRight.textContent = "蓝方(上→下)";
    }

    elBtnThink.querySelector("span").textContent =
      state.mode === "analysis" ? "⚡ 计算最佳提示 (不落子)" : "⚡ 立即让 AI 走当前步";

    // Turn strip
    elTurnDot.className = "turn-dot";
    let rec = null;
    let moveItems = [];

    if (g === "xiangqi") {
      const xq = state.xq;
      rec = xq.lastRec;
      moveItems = xq.moves.map((m) => m.cn);
      if (xq.status === 1) {
        elTurnDot.classList.add("win");
        elTurnText.textContent = "红方胜！";
        elBoardHint.textContent = "对局已结束，可悔棋或重新开局";
      } else if (xq.status === 2) {
        elTurnDot.classList.add("win");
        elTurnText.textContent = "黑方胜！";
        elBoardHint.textContent = "对局已结束，可悔棋或重新开局";
      } else if (xq.status === 3) {
        elTurnDot.classList.add("win");
        elTurnText.textContent = "和棋（子力不足）";
        elBoardHint.textContent = "双方均无进攻子力";
      } else {
        elTurnDot.classList.add(xq.side === 0 ? "red" : "black");
        elTurnText.textContent =
          (xq.side === 0 ? "红方走棋" : "黑方走棋") + (xq.inCheck ? " · 将军!" : "");
        elBoardHint.textContent =
          state.mode === "analysis"
            ? "分析模式：自由点击双方落子，按 Space 获取最佳提示"
            : xq.selected
            ? "点击高亮圆点落子，或点击其他己方棋子切换"
            : "点击棋子选择，再点击目标位置落子";
      }
    } else if (g === "gomoku") {
      const gm = state.gm;
      rec = gm.lastRec;
      moveItems = gm.moves.map((m) => m.coord);
      if (gm.winner === 1) {
        elTurnDot.classList.add("win");
        elTurnText.textContent = "黑棋五连胜！";
        elBoardHint.textContent = "对局已结束，可悔棋或重新开局";
      } else if (gm.winner === 2) {
        elTurnDot.classList.add("win");
        elTurnText.textContent = "白棋获胜！";
        elBoardHint.textContent = "对局已结束，可悔棋或重新开局";
      } else if (gm.winner === 3) {
        elTurnDot.classList.add("win");
        elTurnText.textContent = "平局";
        elBoardHint.textContent = "棋盘已满";
      } else {
        elTurnDot.classList.add(gm.side === 1 ? "black" : "white");
        elTurnText.textContent = gm.side === 1 ? "黑棋落子" : "白棋落子";
        elBoardHint.textContent =
          state.mode === "analysis"
            ? "分析模式：点击任意空交叉点摆子，按 Space 计算最佳提示"
            : gm.renju
            ? "连珠规则：红色 × 为黑棋禁手点"
            : "点击交叉点直接落子（AI 自动推演应手）";
      }
    } else {
      const ck = state.ck;
      rec = ck.lastRec;
      moveItems = ck.moves.map((m) => m.label);
      if (ck.winner === 1) {
        elTurnDot.classList.add("win");
        elTurnText.textContent = "红方率先占满对营获胜！";
        elBoardHint.textContent = "对局已结束，可悔棋或重新开局";
      } else if (ck.winner === 2) {
        elTurnDot.classList.add("win");
        elTurnText.textContent = "蓝方率先占满对营获胜！";
        elBoardHint.textContent = "对局已结束，可悔棋或重新开局";
      } else {
        elTurnDot.classList.add(ck.side === 1 ? "red" : "blue");
        elTurnText.textContent = ck.side === 1 ? "红方走棋" : "蓝方走棋";
        elBoardHint.textContent =
          ck.selected >= 0
            ? "悬停高亮孔位可预览连跳路线，点击即完成跳跃"
            : ck.longJump
            ? "对称长跳模式：可沿直线隔一子对称飞跳并连跳"
            : "点击棋子查看所有可走与连跳目标（金色圈=连跳）";
      }
    }

    // Hero recommendation card
    if (!rec) {
      elRecTag.className = "tag-pill";
      elRecTag.textContent = "待计算";
      elRecMove.textContent = "—";
      elRecSub.textContent =
        state.mode === "vs-ai"
          ? "您落子后 AI 将自动给出最佳着法"
          : "点击「计算最佳提示」或按 Space 键";
      elEvalFill.style.width = "50%";
      elEvalScore.textContent = "均势 (0.00)";
      elStatDepth.textContent = "—";
      elStatNodes.textContent = "—";
      elStatSpeed.textContent = "—";
      elPvSeq.textContent = "暂无";
    } else {
      const [tagLabel, tagCls] = TAG_MAP[rec.tag] || [rec.tag || "推荐", "search"];
      elRecTag.className = "tag-pill " + tagCls;
      elRecTag.textContent = tagLabel;
      elRecMove.textContent = rec.moveText;
      elRecSub.textContent = rec.subText;

      // Eval bar normalization
      const firstName = g === "gomoku" ? "黑" : "红";
      const secondName = g === "xiangqi" ? "黑" : g === "gomoku" ? "白" : "蓝";
      const sf = rec.scoreForFirst;
      let pct = 50;
      let scoreTxt = "均势";
      if (rec.isMate) {
        pct = sf >= 0 ? 98 : 2;
        scoreTxt = `${sf >= 0 ? firstName : secondName}必胜`;
      } else {
        const scale = g === "xiangqi" ? 420 : g === "gomoku" ? 6000 : 750;
        pct = Math.max(4, Math.min(96, 50 + 46 * Math.tanh(sf / scale)));
        const units = (Math.abs(sf) / (g === "xiangqi" ? 100 : g === "gomoku" ? 1000 : 145)).toFixed(2);
        if (Math.abs(sf) < (g === "xiangqi" ? 25 : g === "gomoku" ? 180 : 35)) {
          scoreTxt = `均势 (${sf >= 0 ? "+" : "-"}${units})`;
        } else {
          scoreTxt = `${sf > 0 ? firstName : secondName}优 +${units}`;
        }
      }
      elEvalFill.style.width = pct.toFixed(1) + "%";
      elEvalScore.textContent = scoreTxt;

      elStatDepth.textContent =
        rec.seldepth && rec.seldepth > rec.depth
          ? `${rec.depth} / ${rec.seldepth} 层`
          : `${rec.depth} 层`;
      elStatNodes.textContent = formatNodes(rec.nodes);
      const ms = Math.max(1, rec.elapsedMs);
      const nps = rec.nodes > 5 ? Math.round((rec.nodes * 1000) / ms) : 0;
      elStatSpeed.textContent = nps > 0 ? `${formatNodes(nps)}/s · ${ms}ms` : `${ms}ms`;
      elPvSeq.textContent = rec.pvText || "—";
    }

    // Undo buttons enabled?
    elBtnUndo1.disabled = moveItems.length < 1;
    elBtnUndo2.disabled = moveItems.length < 2;

    // Move history list
    elMoveCount.textContent = `${moveItems.length} 步`;
    if (moveItems.length === 0) {
      elMoveList.innerHTML = '<div class="empty-log">尚无着法记录</div>';
    } else {
      let html = "";
      for (let i = 0; i < moveItems.length; i += 2) {
        const num = i / 2 + 1;
        const p1 = moveItems[i] || "";
        const p2 = moveItems[i + 1] || "";
        html += `<div class="move-row"><span class="move-num">${num}.</span><span class="move-p1">${escapeHtml(p1)}</span><span class="move-p2">${escapeHtml(p2)}</span></div>`;
      }
      elMoveList.innerHTML = html;
      elMoveList.scrollTop = elMoveList.scrollHeight;
    }
  }

  function escapeHtml(s) {
    return String(s).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
  }

  // ===================== Canvas Sizing =====================
  function resizeCanvas() {
    const availW = Math.max(300, Math.min(712, canvasFrame.clientWidth - 24));
    const maxH = Math.max(420, window.innerHeight - 175);
    let cssW, cssH;

    if (state.game === "xiangqi") {
      const ratio = 10.75 / 9.75;
      cssW = Math.min(availW, maxH / ratio);
      cssH = cssW * ratio;
    } else if (state.game === "gomoku") {
      cssW = Math.min(availW, maxH);
      cssH = cssW;
    } else {
      const ratio = 1.08;
      cssW = Math.min(availW, maxH / ratio);
      cssH = cssW * ratio;
    }

    cssW = Math.round(cssW);
    cssH = Math.round(cssH);
    const dpr = Math.min(window.devicePixelRatio || 1, 2.5);
    canvas.style.width = cssW + "px";
    canvas.style.height = cssH + "px";
    canvas.width = Math.round(cssW * dpr);
    canvas.height = Math.round(cssH * dpr);
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    layout.w = cssW;
    layout.h = cssH;
  }

  // ===================== Arrow Drawing Helper =====================
  function drawArrow(x1, y1, x2, y2, color, width = 5, dashed = false) {
    const dx = x2 - x1;
    const dy = y2 - y1;
    const len = Math.hypot(dx, dy);
    if (len < 6) return;
    const ux = dx / len, uy = dy / len;
    const headLen = Math.min(18, Math.max(11, width * 3.2));
    const ex = x2 - ux * (headLen * 0.65);
    const ey = y2 - uy * (headLen * 0.65);

    ctx.save();
    ctx.strokeStyle = color;
    ctx.fillStyle = color;
    ctx.lineWidth = width;
    ctx.lineCap = "round";
    ctx.shadowColor = "rgba(0,0,0,0.35)";
    ctx.shadowBlur = 6;
    if (dashed) ctx.setLineDash([8, 6]);
    ctx.beginPath();
    ctx.moveTo(x1, y1);
    ctx.lineTo(ex, ey);
    ctx.stroke();

    ctx.setLineDash([]);
    ctx.beginPath();
    ctx.moveTo(x2, y2);
    ctx.lineTo(x2 - ux * headLen - uy * (headLen * 0.56), y2 - uy * headLen + ux * (headLen * 0.56));
    ctx.lineTo(x2 - ux * headLen + uy * (headLen * 0.56), y2 - uy * headLen - ux * (headLen * 0.56));
    ctx.closePath();
    ctx.fill();
    ctx.restore();
  }

  function drawCornerBrackets(x, y, rad, color, lw = 2.6) {
    const s = rad * 0.42;
    ctx.save();
    ctx.strokeStyle = color;
    ctx.lineWidth = lw;
    ctx.lineCap = "round";
    const corners = [
      [-1, -1], [1, -1], [-1, 1], [1, 1],
    ];
    for (const [sx, sy] of corners) {
      const cx = x + sx * rad, cy = y + sy * rad;
      ctx.beginPath();
      ctx.moveTo(cx - sx * s, cy);
      ctx.lineTo(cx, cy);
      ctx.lineTo(cx, cy - sy * s);
      ctx.stroke();
    }
    ctx.restore();
  }

  // ===================== Render: Xiangqi =====================
  function renderXiangqi() {
    const xq = state.xq;
    const W = layout.w, H = layout.h;
    const padX = W * 0.075;
    const padY = H * 0.068;
    const cell = Math.min((W - padX * 2) / 8, (H - padY * 2) / 9);
    const ox = (W - cell * 8) / 2;
    const oy = (H - cell * 9) / 2;
    layout.xq = { ox, oy, cell };

    const toXY = (r, c) => {
      const dr = xq.flipped ? 9 - r : r;
      const dc = xq.flipped ? 8 - c : c;
      return [ox + dc * cell, oy + dr * cell];
    };

    // Wood background
    const bg = ctx.createLinearGradient(0, 0, W, H);
    bg.addColorStop(0, "#e5c287");
    bg.addColorStop(0.5, "#d8af6d");
    bg.addColorStop(1, "#c79a56");
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, W, H);

    // Subtle wood grain lines
    ctx.save();
    ctx.strokeStyle = "rgba(110, 68, 22, 0.055)";
    ctx.lineWidth = 1;
    for (let y = 8; y < H; y += 11) {
      ctx.beginPath();
      ctx.moveTo(0, y + Math.sin(y * 0.05) * 3);
      ctx.bezierCurveTo(W * 0.35, y - 4, W * 0.65, y + 4, W, y);
      ctx.stroke();
    }
    ctx.restore();

    // Outer decorative frame
    ctx.strokeStyle = "#4d2f12";
    ctx.lineWidth = 2.8;
    ctx.strokeRect(ox - 7, oy - 7, cell * 8 + 14, cell * 9 + 14);
    ctx.lineWidth = 1.4;
    ctx.strokeRect(ox, oy, cell * 8, cell * 9);

    // Horizontal lines
    for (let r = 1; r < 9; r++) {
      ctx.beginPath();
      ctx.moveTo(ox, oy + r * cell);
      ctx.lineTo(ox + cell * 8, oy + r * cell);
      ctx.stroke();
    }
    // Vertical lines (split at river!)
    for (let c = 1; c < 8; c++) {
      ctx.beginPath();
      ctx.moveTo(ox + c * cell, oy);
      ctx.lineTo(ox + c * cell, oy + 4 * cell);
      ctx.moveTo(ox + c * cell, oy + 5 * cell);
      ctx.lineTo(ox + c * cell, oy + 9 * cell);
      ctx.stroke();
    }

    // Palace diagonals
    const drawX = (r0) => {
      ctx.beginPath();
      ctx.moveTo(ox + 3 * cell, oy + r0 * cell);
      ctx.lineTo(ox + 5 * cell, oy + (r0 + 2) * cell);
      ctx.moveTo(ox + 5 * cell, oy + r0 * cell);
      ctx.lineTo(ox + 3 * cell, oy + (r0 + 2) * cell);
      ctx.stroke();
    };
    drawX(0);
    drawX(7);

    // Cannon & Pawn corner ticks
    const drawMark = (r, c) => {
      const [x, y] = [ox + c * cell, oy + r * cell];
      const g = cell * 0.09, l = cell * 0.19;
      ctx.lineWidth = 1.25;
      const sides = [];
      if (c > 0) sides.push([-1, -1], [-1, 1]);
      if (c < 8) sides.push([1, -1], [1, 1]);
      for (const [sx, sy] of sides) {
        ctx.beginPath();
        ctx.moveTo(x + sx * (g + l), y + sy * g);
        ctx.lineTo(x + sx * g, y + sy * g);
        ctx.lineTo(x + sx * g, y + sy * (g + l));
        ctx.stroke();
      }
    };
    [
      [2, 1], [2, 7], [7, 1], [7, 7],
      [3, 0], [3, 2], [3, 4], [3, 6], [3, 8],
      [6, 0], [6, 2], [6, 4], [6, 6], [6, 8],
    ].forEach(([r, c]) => drawMark(r, c));

    // River text (楚河 漢界)
    ctx.save();
    ctx.fillStyle = "rgba(74, 44, 16, 0.72)";
    ctx.font = `600 ${Math.round(cell * 0.5)}px "STKaiti", "Kaiti SC", "Songti SC", serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    const ry = oy + 4.5 * cell;
    if (!xq.flipped) {
      ctx.fillText("楚 河", ox + 2 * cell, ry);
      ctx.fillText("漢 界", ox + 6 * cell, ry);
    } else {
      ctx.fillText("漢 界", ox + 2 * cell, ry);
      ctx.fillText("楚 河", ox + 6 * cell, ry);
    }
    ctx.restore();

    // File labels
    if (state.showCoords) {
      ctx.save();
      ctx.fillStyle = "rgba(68, 40, 14, 0.78)";
      ctx.font = `600 ${Math.max(10, Math.round(cell * 0.23))}px "PingFang SC", sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      const topLabels = xq.flipped ? [...RED_FILES].reverse() : BLK_FILES;
      const botLabels = xq.flipped ? [...BLK_FILES].reverse() : RED_FILES;
      for (let c = 0; c < 9; c++) {
        ctx.fillText(topLabels[c], ox + c * cell, oy - Math.max(15, cell * 0.34));
        ctx.fillText(botLabels[c], ox + c * cell, oy + 9 * cell + Math.max(15, cell * 0.34));
      }
      ctx.restore();
    }

    // Last move highlight brackets
    if (xq.lastMove) {
      const [fx, fy] = toXY(xq.lastMove.from[0], xq.lastMove.from[1]);
      const [tx, ty] = toXY(xq.lastMove.to[0], xq.lastMove.to[1]);
      const col = xq.lastMove.isAi ? "rgba(217, 119, 6, 0.9)" : "rgba(37, 99, 235, 0.75)";
      drawCornerBrackets(fx, fy, cell * 0.44, col, 2.5);
      drawCornerBrackets(tx, ty, cell * 0.46, col, 2.8);
    }

    // Draw pieces
    const pr = cell * 0.435;
    for (let r = 0; r < 10; r++) {
      for (let c = 0; c < 9; c++) {
        const ch = xq.board[r]?.[c];
        if (!ch) continue;
        const [x, y] = toXY(r, c);
        const red = isRedPiece(ch);
        const isSel = xq.selected && xq.selected[0] === r && xq.selected[1] === c;
        const isCheckedKing = xq.inCheck && ((xq.side === 0 && ch === "K") || (xq.side === 1 && ch === "k"));

        ctx.save();
        if (isCheckedKing) {
          ctx.beginPath();
          ctx.arc(x, y, pr + 6, 0, Math.PI * 2);
          ctx.fillStyle = "rgba(220, 38, 38, 0.42)";
          ctx.fill();
        }
        if (isSel) {
          ctx.beginPath();
          ctx.arc(x, y, pr + 5, 0, Math.PI * 2);
          ctx.fillStyle = "rgba(245, 158, 11, 0.55)";
          ctx.fill();
        }

        // Piece disc with shadow
        ctx.shadowColor = "rgba(28, 16, 4, 0.48)";
        ctx.shadowBlur = isSel ? 12 : 6;
        ctx.shadowOffsetY = isSel ? 4 : 2.5;
        const grad = ctx.createRadialGradient(x - pr * 0.3, y - pr * 0.3, pr * 0.1, x, y, pr);
        grad.addColorStop(0, "#fff8e8");
        grad.addColorStop(0.75, "#f1dfb9");
        grad.addColorStop(1, "#cfb07b");
        ctx.fillStyle = grad;
        ctx.beginPath();
        ctx.arc(x, y, pr, 0, Math.PI * 2);
        ctx.fill();

        // Outer rim
        ctx.shadowColor = "transparent";
        ctx.strokeStyle = isSel ? "#f59e0b" : "#6c4820";
        ctx.lineWidth = isSel ? 2.5 : 1.6;
        ctx.stroke();

        // Inner engraved ring
        ctx.beginPath();
        ctx.arc(x, y, pr * 0.83, 0, Math.PI * 2);
        ctx.strokeStyle = red ? "rgba(181, 38, 26, 0.72)" : "rgba(26, 29, 36, 0.72)";
        ctx.lineWidth = 1.4;
        ctx.stroke();

        // Calligraphy character
        ctx.fillStyle = red ? "#b5261a" : "#181c24";
        ctx.font = `700 ${Math.round(pr * 1.14)}px "STKaiti", "Kaiti SC", "Songti SC", "SimSun", serif`;
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(XQ_CHARS[ch] || ch, x, y + 1);
        ctx.restore();
      }
    }

    // Legal moves overlay for selected piece
    if (xq.selected) {
      const [sr, sc] = xq.selected;
      for (const mv of xq.legalMoves) {
        if (mv.from[0] !== sr || mv.from[1] !== sc) continue;
        const [tr, tc] = mv.to;
        const [tx, ty] = toXY(tr, tc);
        const isCap = xq.board[tr][tc] !== "";
        ctx.save();
        if (isCap) {
          ctx.beginPath();
          ctx.arc(tx, ty, pr + 2, 0, Math.PI * 2);
          ctx.strokeStyle = "#dc2626";
          ctx.lineWidth = 3.5;
          ctx.stroke();
        } else {
          ctx.beginPath();
          ctx.arc(tx, ty, cell * 0.15, 0, Math.PI * 2);
          ctx.fillStyle = "rgba(16, 185, 129, 0.88)";
          ctx.fill();
          ctx.strokeStyle = "rgba(255,255,255,0.8)";
          ctx.lineWidth = 1.5;
          ctx.stroke();
        }
        ctx.restore();
      }
    }

    // AI last move subtle arrow
    if (xq.lastMove && xq.lastMove.isAi && !xq.hintMove) {
      const [fx, fy] = toXY(xq.lastMove.from[0], xq.lastMove.from[1]);
      const [tx, ty] = toXY(xq.lastMove.to[0], xq.lastMove.to[1]);
      drawArrow(fx, fy, tx, ty, "rgba(245, 158, 11, 0.72)", 5);
    }

    // Hint arrow (analysis mode)
    if (xq.hintMove) {
      const [fx, fy] = toXY(xq.hintMove.from[0], xq.hintMove.from[1]);
      const [tx, ty] = toXY(xq.hintMove.to[0], xq.hintMove.to[1]);
      drawCornerBrackets(fx, fy, cell * 0.48, "#10b981", 3);
      drawCornerBrackets(tx, ty, cell * 0.48, "#10b981", 3);
      drawArrow(fx, fy, tx, ty, "rgba(16, 185, 129, 0.92)", 6.5);
    }
  }

  // ===================== Render: Gomoku =====================
  function renderGomoku() {
    const gm = state.gm;
    const W = layout.w, H = layout.h;
    const pad = W * 0.068;
    const cell = (W - pad * 2) / 14;
    const ox = (W - cell * 14) / 2;
    const oy = (H - cell * 14) / 2;
    layout.gm = { ox, oy, cell };

    const toXY = (r, c) => {
      const dr = gm.flipped ? 14 - r : r;
      const dc = gm.flipped ? 14 - c : c;
      return [ox + dc * cell, oy + dr * cell];
    };

    // Kaya wood background
    const bg = ctx.createLinearGradient(0, 0, W, H);
    bg.addColorStop(0, "#e6c382");
    bg.addColorStop(0.5, "#d8af66");
    bg.addColorStop(1, "#c79a4e");
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, W, H);

    // Subtle grain
    ctx.save();
    ctx.strokeStyle = "rgba(105, 65, 15, 0.05)";
    for (let y = 6; y < H; y += 9) {
      ctx.beginPath();
      ctx.moveTo(0, y);
      ctx.lineTo(W, y + Math.cos(y * 0.04) * 2);
      ctx.stroke();
    }
    ctx.restore();

    // Grid lines
    ctx.strokeStyle = "#4b3214";
    for (let i = 0; i < 15; i++) {
      ctx.lineWidth = i === 0 || i === 14 ? 2 : 1;
      ctx.beginPath();
      ctx.moveTo(ox, oy + i * cell);
      ctx.lineTo(ox + 14 * cell, oy + i * cell);
      ctx.stroke();
      ctx.beginPath();
      ctx.moveTo(ox + i * cell, oy);
      ctx.lineTo(ox + i * cell, oy + 14 * cell);
      ctx.stroke();
    }

    // Star points (天元 & 星位)
    ctx.fillStyle = "#3c260e";
    for (const [r, c] of [[7, 7], [3, 3], [3, 11], [11, 3], [11, 11]]) {
      const [x, y] = [ox + c * cell, oy + r * cell];
      ctx.beginPath();
      ctx.arc(x, y, Math.max(3, cell * 0.115), 0, Math.PI * 2);
      ctx.fill();
    }

    // Coordinates (A-O, 1-15)
    if (state.showCoords) {
      ctx.save();
      ctx.fillStyle = "rgba(65, 40, 14, 0.78)";
      ctx.font = `600 ${Math.max(10, Math.round(cell * 0.31))}px ui-monospace, SFMono-Regular, monospace`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      const off = Math.max(14, pad * 0.5);
      for (let i = 0; i < 15; i++) {
        const colIdx = gm.flipped ? 14 - i : i;
        const rowIdx = gm.flipped ? 14 - i : i;
        const letter = String.fromCharCode(65 + colIdx);
        const num = String(15 - rowIdx);
        ctx.fillText(letter, ox + i * cell, oy - off);
        ctx.fillText(letter, ox + i * cell, oy + 14 * cell + off);
        ctx.fillText(num, ox - off, oy + i * cell);
        ctx.fillText(num, ox + 14 * cell + off, oy + i * cell);
      }
      ctx.restore();
    }

    // Renju forbidden markers (for BLACK's turn)
    if (gm.renju && gm.side === 1 && gm.winner === 0) {
      ctx.save();
      ctx.strokeStyle = "rgba(220, 38, 38, 0.85)";
      ctx.lineWidth = 2.2;
      const s = cell * 0.22;
      for (const [fr, fc] of gm.forbidden) {
        const [x, y] = toXY(fr, fc);
        ctx.beginPath();
        ctx.moveTo(x - s, y - s);
        ctx.lineTo(x + s, y + s);
        ctx.moveTo(x + s, y - s);
        ctx.lineTo(x - s, y + s);
        ctx.stroke();
      }
      ctx.restore();
    }

    // Hover preview stone
    if (gm.hover && gm.winner === 0 && !state.thinking) {
      const [hr, hc] = gm.hover;
      if (gm.board[hr * 15 + hc] === 0) {
        const [x, y] = toXY(hr, hc);
        ctx.save();
        ctx.beginPath();
        ctx.arc(x, y, cell * 0.42, 0, Math.PI * 2);
        ctx.fillStyle = gm.side === 1 ? "rgba(20,20,24,0.32)" : "rgba(255,255,255,0.48)";
        ctx.fill();
        ctx.restore();
      }
    }

    // Stones
    const sr = cell * 0.445;
    for (let r = 0; r < 15; r++) {
      for (let c = 0; c < 15; c++) {
        const p = gm.board[r * 15 + c];
        if (!p) continue;
        const [x, y] = toXY(r, c);
        ctx.save();
        ctx.shadowColor = "rgba(25, 16, 5, 0.46)";
        ctx.shadowBlur = 5;
        ctx.shadowOffsetX = 1;
        ctx.shadowOffsetY = 2;

        const g = ctx.createRadialGradient(x - sr * 0.32, y - sr * 0.34, sr * 0.08, x, y, sr);
        if (p === 1) {
          g.addColorStop(0, "#5a5f68");
          g.addColorStop(0.35, "#23262b");
          g.addColorStop(1, "#0b0c0e");
        } else {
          g.addColorStop(0, "#ffffff");
          g.addColorStop(0.65, "#f0eee9");
          g.addColorStop(1, "#c7c3ba");
        }
        ctx.fillStyle = g;
        ctx.beginPath();
        ctx.arc(x, y, sr, 0, Math.PI * 2);
        ctx.fill();
        ctx.restore();
      }
    }

    // Last move marker
    if (gm.lastMove) {
      const [x, y] = toXY(gm.lastMove.r, gm.lastMove.c);
      ctx.save();
      ctx.beginPath();
      ctx.arc(x, y, sr * 0.34, 0, Math.PI * 2);
      ctx.fillStyle = gm.lastMove.isAi ? "#f59e0b" : "#ef4444";
      ctx.fill();
      ctx.strokeStyle = "#fff";
      ctx.lineWidth = 1.6;
      ctx.stroke();

      if (gm.lastMove.isAi) {
        ctx.beginPath();
        ctx.arc(x, y, sr + 3.5, 0, Math.PI * 2);
        ctx.strokeStyle = "rgba(245, 158, 11, 0.88)";
        ctx.lineWidth = 2.6;
        ctx.stroke();
      }
      ctx.restore();
    }

    // Hint move marker (analysis mode)
    if (gm.hintMove && gm.board[gm.hintMove.r * 15 + gm.hintMove.c] === 0) {
      const [x, y] = toXY(gm.hintMove.r, gm.hintMove.c);
      ctx.save();
      ctx.beginPath();
      ctx.arc(x, y, sr * 0.96, 0, Math.PI * 2);
      ctx.fillStyle = "rgba(16, 185, 129, 0.32)";
      ctx.fill();
      ctx.strokeStyle = "#10b981";
      ctx.lineWidth = 3;
      ctx.stroke();
      ctx.fillStyle = "#064e3b";
      ctx.font = `800 ${Math.round(cell * 0.42)}px sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText("★", x, y + 1);
      ctx.restore();
    }

    // Winning 5-in-a-row line
    if (gm.winLine.length >= 5) {
      const a = toXY(gm.winLine[0][0], gm.winLine[0][1]);
      const b = toXY(gm.winLine[gm.winLine.length - 1][0], gm.winLine[gm.winLine.length - 1][1]);
      ctx.save();
      ctx.strokeStyle = "rgba(16, 185, 129, 0.92)";
      ctx.lineWidth = 5.5;
      ctx.lineCap = "round";
      ctx.shadowColor = "rgba(16, 185, 129, 0.6)";
      ctx.shadowBlur = 10;
      ctx.beginPath();
      ctx.moveTo(a[0], a[1]);
      ctx.lineTo(b[0], b[1]);
      ctx.stroke();
      ctx.restore();
    }
  }

  // ===================== Render: Chinese Checkers =====================
  function renderCheckers() {
    const ck = state.ck;
    const W = layout.w, H = layout.h;
    if (!ck.holes.length) return;

    const padX = W * 0.085;
    const padY = H * 0.065;
    // x spans [-6, +6] (width 12), r spans [-8, +8] (height 16 * sqrt(3)/2 ≈ 13.856)
    const sq3_2 = Math.sqrt(3) / 2;
    const spacing = Math.min((W - padX * 2) / 12, (H - padY * 2) / (16 * sq3_2));
    const cx = W / 2;
    const cy = H / 2;
    const holeR = spacing * 0.34;

    const toXY = (h) => {
      const sign = ck.flipped ? -1 : 1;
      return [cx + sign * h.x * spacing, cy + sign * h.r * spacing * sq3_2];
    };
    const posCache = ck.holes.map(toXY);
    layout.ck = { posCache, spacing, holeR };

    // Warm dark-rimmed wood background
    const bg = ctx.createRadialGradient(cx, cy, spacing * 1.5, cx, cy, Math.max(W, H) * 0.65);
    bg.addColorStop(0, "#ebd1a0");
    bg.addColorStop(0.65, "#d8b06c");
    bg.addColorStop(1, "#b98a47");
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, W, H);

    // Subtle circular board ring
    ctx.save();
    ctx.beginPath();
    ctx.arc(cx, cy, spacing * 7.65, 0, Math.PI * 2);
    ctx.fillStyle = "rgba(255, 245, 224, 0.28)";
    ctx.fill();
    ctx.strokeStyle = "rgba(92, 56, 20, 0.45)";
    ctx.lineWidth = 2.5;
    ctx.stroke();
    ctx.restore();

    // Tinted star triangles for Red (bottom) and Blue (top) camps + neutral side tips
    const drawTri = (qrs, fill, stroke) => {
      ctx.save();
      ctx.beginPath();
      qrs.forEach(([q, r], idx) => {
        const x = q + r * 0.5;
        const sign = ck.flipped ? -1 : 1;
        const px = cx + sign * x * spacing;
        const py = cy + sign * r * spacing * sq3_2;
        if (idx === 0) ctx.moveTo(px, py);
        else ctx.lineTo(px, py);
      });
      ctx.closePath();
      ctx.fillStyle = fill;
      ctx.fill();
      ctx.strokeStyle = stroke;
      ctx.lineWidth = 1.5;
      ctx.stroke();
      ctx.restore();
    };

    // Blue camp (top: r=-8..-5)
    drawTri(
      [[4, -8], [4, -4.6], [0.6, -4.6]],
      "rgba(59, 130, 246, 0.22)",
      "rgba(37, 99, 235, 0.5)"
    );
    // Red camp (bottom: r=5..8)
    drawTri(
      [[-4, 8], [-4, 4.6], [-0.6, 4.6]],
      "rgba(220, 38, 38, 0.2)",
      "rgba(185, 28, 28, 0.5)"
    );
    // 4 neutral side tips
    const nFill = "rgba(120, 82, 34, 0.1)";
    const nStroke = "rgba(120, 82, 34, 0.25)";
    drawTri([[-4, -4], [-0.6, -4], [-4, -0.6]], nFill, nStroke);
    drawTri([[8, -4], [4.6, -4], [4.6, -0.6]], nFill, nStroke);
    drawTri([[-8, 4], [-4.6, 4], [-4.6, 0.6]], nFill, nStroke);
    drawTri([[4, 4], [0.6, 4], [4, 0.6]], nFill, nStroke);

    // Connecting hex lattice lines
    const byQR = new Map();
    for (const h of ck.holes) byQR.set(`${h.q},${h.r}`, h.id);
    ctx.save();
    ctx.strokeStyle = "rgba(82, 50, 18, 0.34)";
    ctx.lineWidth = 1.15;
    const dirs = [[1, 0], [0, 1], [1, -1]];
    for (const h of ck.holes) {
      const [x1, y1] = posCache[h.id];
      for (const [dq, dr] of dirs) {
        const nid = byQR.get(`${h.q + dq},${h.r + dr}`);
        if (nid !== undefined) {
          const [x2, y2] = posCache[nid];
          ctx.beginPath();
          ctx.moveTo(x1, y1);
          ctx.lineTo(x2, y2);
          ctx.stroke();
        }
      }
    }
    ctx.restore();

    // Row coordinate labels (1..17)
    if (state.showCoords) {
      ctx.save();
      ctx.fillStyle = "rgba(75, 45, 16, 0.65)";
      ctx.font = `600 ${Math.max(9, Math.round(spacing * 0.26))}px ui-monospace, monospace`;
      ctx.textAlign = "right";
      ctx.textBaseline = "middle";
      for (let r = -8; r <= 8; r++) {
        let minX = Infinity;
        let rowY = 0;
        for (const h of ck.holes) {
          if (h.r === r) {
            const [hx, hy] = posCache[h.id];
            if (hx < minX) minX = hx;
            rowY = hy;
          }
        }
        ctx.fillText(String(r + 9), minX - holeR - 7, rowY);
      }
      ctx.restore();
    }

    // Legal target map for quick lookup
    const legalMap = new Map();
    for (const t of ck.legalTargets) legalMap.set(t.to, t.path);

    // Draw recessed empty holes
    for (const h of ck.holes) {
      const [x, y] = posCache[h.id];
      const p = ck.board[h.id];
      if (p !== 0) continue;
      ctx.save();
      ctx.beginPath();
      ctx.arc(x, y, holeR * 0.72, 0, Math.PI * 2);
      if (h.zone === "red") ctx.fillStyle = "rgba(185, 28, 28, 0.24)";
      else if (h.zone === "blue") ctx.fillStyle = "rgba(37, 99, 235, 0.24)";
      else ctx.fillStyle = "rgba(72, 46, 18, 0.26)";
      ctx.fill();
      ctx.strokeStyle = "rgba(62, 38, 12, 0.42)";
      ctx.lineWidth = 1;
      ctx.stroke();

      // Legal move indicator
      if (legalMap.has(h.id)) {
        const path = legalMap.get(h.id);
        const isJump = path.length > 2 || (path.length === 2 && Math.hypot(
          posCache[path[1]][0] - posCache[path[0]][0],
          posCache[path[1]][1] - posCache[path[0]][1]
        ) > spacing * 1.35);
        ctx.beginPath();
        ctx.arc(x, y, holeR * (isJump ? 0.92 : 0.72), 0, Math.PI * 2);
        ctx.fillStyle = isJump ? "rgba(245, 158, 11, 0.35)" : "rgba(16, 185, 129, 0.35)";
        ctx.fill();
        ctx.strokeStyle = isJump ? "#d97706" : "#059669";
        ctx.lineWidth = isJump ? 2.6 : 2.1;
        ctx.stroke();
      }
      ctx.restore();
    }

    // Helper to draw multi-hop path with numbered waypoints
    const drawJumpPath = (path, color, dashed = false) => {
      if (!path || path.length < 2) return;
      for (let i = 0; i < path.length - 1; i++) {
        const [x1, y1] = posCache[path[i]];
        const [x2, y2] = posCache[path[i + 1]];
        drawArrow(x1, y1, x2, y2, color, 4.2, dashed);
      }
      if (path.length > 2) {
        for (let i = 1; i < path.length - 1; i++) {
          const [wx, wy] = posCache[path[i]];
          ctx.save();
          ctx.beginPath();
          ctx.arc(wx, wy, Math.max(8, holeR * 0.56), 0, Math.PI * 2);
          ctx.fillStyle = color;
          ctx.fill();
          ctx.fillStyle = "#fff";
          ctx.font = `800 ${Math.max(9, Math.round(holeR * 0.72))}px sans-serif`;
          ctx.textAlign = "center";
          ctx.textBaseline = "middle";
          ctx.fillText(String(i), wx, wy + 0.5);
          ctx.restore();
        }
      }
    };

    // Last move path (underneath marbles)
    if (ck.lastMove && !ck.hintMove) {
      const col = ck.lastMove.isAi ? "rgba(217, 119, 6, 0.85)" : "rgba(59, 130, 246, 0.55)";
      drawJumpPath(ck.lastMove.path, col, true);
    }

    // Draw glossy marbles
    const mr = holeR * 1.12;
    for (const h of ck.holes) {
      const p = ck.board[h.id];
      if (!p) continue;
      const [x, y] = posCache[h.id];
      const isSel = h.id === ck.selected;
      const isLastDst = ck.lastMove && ck.lastMove.to === h.id;

      ctx.save();
      if (isSel) {
        ctx.beginPath();
        ctx.arc(x, y, mr + 5, 0, Math.PI * 2);
        ctx.fillStyle = "rgba(245, 158, 11, 0.58)";
        ctx.fill();
      } else if (isLastDst && ck.lastMove.isAi) {
        ctx.beginPath();
        ctx.arc(x, y, mr + 3.5, 0, Math.PI * 2);
        ctx.strokeStyle = "#f59e0b";
        ctx.lineWidth = 2.6;
        ctx.stroke();
      }

      ctx.shadowColor = "rgba(20, 12, 4, 0.52)";
      ctx.shadowBlur = isSel ? 10 : 5;
      ctx.shadowOffsetY = 2.5;
      const g = ctx.createRadialGradient(x - mr * 0.35, y - mr * 0.35, mr * 0.08, x, y, mr);
      if (p === 1) {
        g.addColorStop(0, "#ff9e92");
        g.addColorStop(0.32, "#e03e2d");
        g.addColorStop(1, "#7f140c");
      } else {
        g.addColorStop(0, "#a5d3ff");
        g.addColorStop(0.32, "#2563eb");
        g.addColorStop(1, "#112b6e");
      }
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(x, y, mr, 0, Math.PI * 2);
      ctx.fill();
      ctx.restore();
    }

    // Hover preview path when choosing destination
    if (ck.selected >= 0 && legalMap.has(ck.hoverHole)) {
      drawJumpPath(legalMap.get(ck.hoverHole), "rgba(16, 185, 129, 0.92)", false);
    }

    // Hint move path (analysis mode)
    if (ck.hintMove) {
      drawJumpPath(ck.hintMove.path, "rgba(16, 185, 129, 0.95)", false);
      const [tx, ty] = posCache[ck.hintMove.to];
      ctx.save();
      ctx.beginPath();
      ctx.arc(tx, ty, mr + 3, 0, Math.PI * 2);
      ctx.strokeStyle = "#10b981";
      ctx.lineWidth = 3;
      ctx.stroke();
      ctx.restore();
    }
  }

  function render() {
    if (!layout.w) resizeCanvas();
    ctx.clearRect(0, 0, layout.w, layout.h);
    if (state.game === "xiangqi") renderXiangqi();
    else if (state.game === "gomoku") renderGomoku();
    else renderCheckers();
  }

  // ===================== Canvas Pointer Events =====================
  function getCanvasPos(ev) {
    const rect = canvas.getBoundingClientRect();
    return [ev.clientX - rect.left, ev.clientY - rect.top];
  }

  canvas.addEventListener("click", async (ev) => {
    if (state.thinking) return;
    if (state.mode === "vs-ai" && isAiTurn()) return;
    const [x, y] = getCanvasPos(ev);

    if (state.game === "xiangqi") {
      const xq = state.xq;
      if (xq.status !== 0) return;
      const { ox, oy, cell } = layout.xq;
      const dc = Math.round((x - ox) / cell);
      const dr = Math.round((y - oy) / cell);
      if (dr < 0 || dr > 9 || dc < 0 || dc > 8) return;
      if (Math.hypot(x - (ox + dc * cell), y - (oy + dr * cell)) > cell * 0.49) return;
      const r = xq.flipped ? 9 - dr : dr;
      const c = xq.flipped ? 8 - dc : dc;

      // Try move if piece selected
      if (xq.selected) {
        const [sr, sc] = xq.selected;
        const match = xq.legalMoves.find(
          (m) => m.from[0] === sr && m.from[1] === sc && m.to[0] === r && m.to[1] === c
        );
        if (match) {
          await applyXiangqiMove(match, false);
          return;
        }
      }
      const ch = xq.board[r][c];
      const own = ch && (xq.side === 0 ? isRedPiece(ch) : !isRedPiece(ch));
      if (own) {
        xq.selected = xq.selected && xq.selected[0] === r && xq.selected[1] === c ? null : [r, c];
      } else {
        xq.selected = null;
      }
      updateUI();
      render();
    } else if (state.game === "gomoku") {
      const gm = state.gm;
      if (gm.winner !== 0) return;
      const { ox, oy, cell } = layout.gm;
      const dc = Math.round((x - ox) / cell);
      const dr = Math.round((y - oy) / cell);
      if (dr < 0 || dr > 14 || dc < 0 || dc > 14) return;
      if (Math.hypot(x - (ox + dc * cell), y - (oy + dr * cell)) > cell * 0.49) return;
      const r = gm.flipped ? 14 - dr : dr;
      const c = gm.flipped ? 14 - dc : dc;
      await applyGomokuMove(r, c, false);
    } else if (state.game === "checkers") {
      const ck = state.ck;
      if (ck.winner !== 0 || !layout.ck) return;
      const { posCache, spacing } = layout.ck;
      let hit = -1, bestD = spacing * 0.48;
      for (let i = 0; i < posCache.length; i++) {
        const d = Math.hypot(x - posCache[i][0], y - posCache[i][1]);
        if (d < bestD) { bestD = d; hit = i; }
      }
      if (hit < 0) return;

      if (ck.selected >= 0) {
        const match = ck.legalTargets.find((t) => t.to === hit);
        if (match) {
          await applyCheckersMove(ck.selected, hit, match.path, false);
          return;
        }
      }
      if (ck.board[hit] === ck.side) {
        if (ck.selected === hit) {
          ck.selected = -1;
          ck.legalTargets = [];
        } else {
          ck.selected = hit;
          const res = await apiPost("/api/checkers/legal", {
            board: ck.board.join(""),
            from: hit,
            long_jump: ck.longJump,
          });
          ck.legalTargets = res.targets || [];
        }
      } else {
        ck.selected = -1;
        ck.legalTargets = [];
      }
      updateUI();
      render();
    }
  });

  canvas.addEventListener("mousemove", (ev) => {
    const [x, y] = getCanvasPos(ev);
    if (state.game === "gomoku" && layout.gm) {
      const gm = state.gm;
      const { ox, oy, cell } = layout.gm;
      const dc = Math.round((x - ox) / cell);
      const dr = Math.round((y - oy) / cell);
      let next = null;
      if (dr >= 0 && dr <= 14 && dc >= 0 && dc <= 14 &&
          Math.hypot(x - (ox + dc * cell), y - (oy + dr * cell)) <= cell * 0.48) {
        next = [gm.flipped ? 14 - dr : dr, gm.flipped ? 14 - dc : dc];
      }
      const same = (!next && !gm.hover) || (next && gm.hover && next[0] === gm.hover[0] && next[1] === gm.hover[1]);
      if (!same) {
        gm.hover = next;
        render();
      }
    } else if (state.game === "checkers" && layout.ck && state.ck.selected >= 0) {
      const { posCache, spacing } = layout.ck;
      let hit = -1, bestD = spacing * 0.48;
      for (let i = 0; i < posCache.length; i++) {
        const d = Math.hypot(x - posCache[i][0], y - posCache[i][1]);
        if (d < bestD) { bestD = d; hit = i; }
      }
      if (hit !== state.ck.hoverHole) {
        state.ck.hoverHole = hit;
        render();
      }
    }
  });

  canvas.addEventListener("mouseleave", () => {
    if (state.game === "gomoku" && state.gm.hover) {
      state.gm.hover = null;
      render();
    } else if (state.game === "checkers" && state.ck.hoverHole !== -1) {
      state.ck.hoverHole = -1;
      render();
    }
  });

  // ===================== Control Wire-ups =====================
  document.querySelectorAll(".tab-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      const next = btn.dataset.game;
      if (next === state.game) return;
      state.reqToken++;
      setThinking(false);
      state.game = next;
      resizeCanvas();
      updateUI();
      render();
    });
  });

  document.getElementById("modeGroup").addEventListener("click", (ev) => {
    const btn = ev.target.closest(".seg-btn");
    if (!btn) return;
    state.mode = btn.dataset.mode;
    document.querySelectorAll("#modeGroup .seg-btn").forEach((b) =>
      b.classList.toggle("active", b === btn)
    );
    state.xq.hintMove = null;
    state.gm.hintMove = null;
    state.ck.hintMove = null;
    updateUI();
    render();
    if (state.mode === "vs-ai" && isAiTurn() && !state.thinking) {
      runAiSearch(true);
    }
  });

  document.getElementById("sideGroup").addEventListener("click", (ev) => {
    const btn = ev.target.closest(".seg-btn");
    if (!btn) return;
    state.firstPlayer = btn.dataset.side;
    document.querySelectorAll("#sideGroup .seg-btn").forEach((b) =>
      b.classList.toggle("active", b === btn)
    );
    updateUI();
    if (state.mode === "vs-ai" && isAiTurn() && !state.thinking) {
      runAiSearch(true);
    }
  });

  document.getElementById("timeGroup").addEventListener("click", (ev) => {
    const btn = ev.target.closest(".seg-btn");
    if (!btn) return;
    state.timeMs = parseInt(btn.dataset.ms, 10);
    document.querySelectorAll("#timeGroup .seg-btn").forEach((b) =>
      b.classList.toggle("active", b === btn)
    );
  });

  document.getElementById("gomokuRuleGroup").addEventListener("click", async (ev) => {
    const btn = ev.target.closest(".seg-btn");
    if (!btn) return;
    const renju = btn.dataset.renju === "1";
    if (renju === state.gm.renju) return;
    state.gm.renju = renju;
    document.querySelectorAll("#gomokuRuleGroup .seg-btn").forEach((b) =>
      b.classList.toggle("active", b === btn)
    );
    if (renju) {
      const info = await apiPost("/api/gomoku/info", {
        board: state.gm.board.join(""),
        renju: true,
      });
      state.gm.forbidden = info.forbidden || [];
    } else {
      state.gm.forbidden = [];
    }
    updateUI();
    render();
  });

  document.getElementById("checkersRuleGroup").addEventListener("click", async (ev) => {
    const btn = ev.target.closest(".seg-btn");
    if (!btn) return;
    const lj = btn.dataset.lj === "1";
    if (lj === state.ck.longJump) return;
    state.ck.longJump = lj;
    document.querySelectorAll("#checkersRuleGroup .seg-btn").forEach((b) =>
      b.classList.toggle("active", b === btn)
    );
    state.ck.selected = -1;
    state.ck.legalTargets = [];
    state.ck.hintMove = null;
    updateUI();
    render();
  });

  elBtnThink.addEventListener("click", () => {
    runAiSearch(state.mode === "vs-ai");
  });
  elBtnUndo1.addEventListener("click", () => undoMoves(1));
  elBtnUndo2.addEventListener("click", () => undoMoves(2));
  elBtnFlip.addEventListener("click", () => {
    if (state.game === "xiangqi") state.xq.flipped = !state.xq.flipped;
    else if (state.game === "gomoku") state.gm.flipped = !state.gm.flipped;
    else state.ck.flipped = !state.ck.flipped;
    render();
  });
  elBtnReset.addEventListener("click", () => {
    if (state.game === "xiangqi") resetXiangqi(true);
    else if (state.game === "gomoku") resetGomoku(true);
    else resetCheckers(true);
  });

  elBtnSound.addEventListener("click", () => {
    state.soundOn = !state.soundOn;
    elBtnSound.textContent = state.soundOn ? "🔊 音效开" : "🔇 音效关";
    elBtnSound.classList.toggle("off", !state.soundOn);
  });
  elBtnCoords.addEventListener("click", () => {
    state.showCoords = !state.showCoords;
    elBtnCoords.textContent = state.showCoords ? "# 坐标开" : "# 坐标关";
    elBtnCoords.classList.toggle("off", !state.showCoords);
    render();
  });

  // Keyboard shortcuts
  window.addEventListener("keydown", (ev) => {
    if (ev.target && ["INPUT", "TEXTAREA", "SELECT"].includes(ev.target.tagName)) return;
    if (ev.code === "Space") {
      ev.preventDefault();
      if (!state.thinking) runAiSearch(state.mode === "vs-ai");
    } else if (ev.key === "z" || ev.key === "Z") {
      ev.preventDefault();
      undoMoves(1);
    } else if (ev.key === "f" || ev.key === "F") {
      ev.preventDefault();
      elBtnFlip.click();
    } else if (ev.key === "r" || ev.key === "R") {
      ev.preventDefault();
      elBtnReset.click();
    }
  });

  window.addEventListener("resize", () => {
    resizeCanvas();
    render();
  });

  // ===================== Bootstrap =====================
  async function boot() {
    try {
      const resp = await fetch("/api/status");
      const info = await resp.json();
      if (!info.ok) throw new Error("Backend not ready");

      state.externalXiangqi = info.external_xiangqi || null;
      state.ck.holes = info.checkers_holes || [];
      state.ck.byId = {};
      for (const h of state.ck.holes) state.ck.byId[h.id] = h;
      state.ck.board = initCheckersBoard();

      if (state.externalXiangqi) {
        elEngineStatus.textContent = `C++17 原生引擎 · 象棋已接入 ${state.externalXiangqi}`;
        elXqEngineBadge.textContent = `外部引擎: ${state.externalXiangqi}`;
      } else {
        elEngineStatus.textContent = "C++17 原生引擎 (-O3) · 已就绪";
        elXqEngineBadge.textContent = "内置 C++17 高速引擎";
      }

      resizeCanvas();
      await resetXiangqi(false);
    } catch (e) {
      elEngineStatus.textContent = "引擎连接失败，请确认 server.py 正在运行";
      showError(e.message);
    }
  }

  boot();
})();
