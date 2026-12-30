/* A versus of more than 4 cars (part of car.c, as showcase.h; not in Lite).
 *
 * The arcade links four cabinets: CSeq has the player's CMachine and three yt::CLxRival, the other cabinets' cars. Here the first three others are those
 * three (P.vs[0..2]) and each further one is a copy more of CLxRival, made as CSeq::Init makes them and run through the same steps at the same moments
 * (the hooks of tools/recomp/mkrcfn.py's BIG list), so all the cars hit, are drawn and pull each other along as the arcade's do.
 *
 * What only knows four cabinets is answered here instead:
 *   the traffic    each copy runs all of it (COtherGen::Init told that it is alone) and sends none; it is the same in all, as it comes and goes by the
 *                  same four places on the road (big_traffic)
 *   the junctions  CBranch::Exec's vote: the first car over the line chooses with its side of the road, once for everybody (BIG.jct)
 *   the finish     the race ends for all as one car passes the goal, whichever it is (CState::Exec sees three others); the places are BIG's
 *   the grid       rows of four, GRID_MM apart; the goal stays where it is */
#define GRID_MM 15000.0f
#define BIG_JCTS 64
#define LX_PACKET_RIVAL 0x210u /* SLxPacketRival in a packet; +0x30 in it the odometer */
#define LX_ODO (LX_PACKET_RIVAL + 0x30u)
#define LX_STATE 0x38u    /* CState's of the sender: 5, 6 its time is up */
#define LX_FINISHED 0x74u
#define LXR_SIZE 0x284u   /* sizeof (yt::CLxRival) */
#define LXR_ON 8u         /* on the road */
#define BAND_DRIVER_PTR (LX_RIVALS + 0x30u) /* CBandDriver: +0 the bands, +4 room to sort them, +8 the room, +0xc how many */
#define HIT_DRIVER_PTR (LX_RIVALS + 0x3cu)  /* CHitDriver: +0 the CHits, +4 the room, +8 how many */
#define BRANCH_RANDOM (BRANCH_EARLY + 4u)

/* what all the cars of a race share (a local race's copies are all in this program) */
static struct {
  int n_jct;
  unsigned char jct[BIG_JCTS]; /* the way at each junction so far: 0 or 1, the area's two */
  float odo[CAR_VERSUS_MAX];   /* each car's odometer (mm) by its seat, as the race stood when it ended */
  uint32_t end;                /* the frame it ended at (0: it runs) */
  uint32_t traf_frame;         /* the frame these are of: what COtherGen::DriveLife gets for its four cabinets */
  float traf_odo[4], traf_speed[4], traf_x[4];
  unsigned char traf_pace[24]; /* CPaceMaker */
} BIG;

static void big_reset(void) { memset(&BIG, 0, sizeof BIG); }

static uint32_t big_lx(int i) { return i < CAR_RIVALS ? M32(LX_RIVALS + 4u * (uint32_t)i) : P.big_lx + 16u * ((LXR_SIZE + 15u) / 16u) * (uint32_t)(i - CAR_RIVALS); }
static uint32_t big_entry(int i) { return i < CAR_RIVALS ? LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i : P.big_e + LX_PCB_STEP * (uint32_t)(i - CAR_RIVALS); }
static uint32_t big_raw(int i) { return P.big_rx + LINK_BUF * (uint32_t)i; }

#if defined(RCF_BIG) && RCF_BIG && !defined(FURA_LITE)
int car_versus_max(void) { return CAR_VERSUS_MAX; }

/* a call from inside the arcade's frame: under its stack, its registers kept */
static uint32_t big_call(uint32_t fn, int n, uint32_t a0, uint32_t a1, uint32_t a2) {
  const rc_cpu_t keep = rc_cpu;
  const uint32_t a[3] = { a0, a1, a2 };
  esp = ((esp - 0x40u) & ~15u) - 4u;
  W32(esp, 0x20200000u);
  for (int i = 0; i < n; ++i) W32(esp + 4u + 4u * (uint32_t)i, a[i]);
  rc_dispatch(fn);
  const uint32_t r = eax;
  rc_cpu = keep;
  return r;
}

/* another car's packet in: kept as it came, and for the arcade's three made one of a link of four whose cabinets all answer at once */
static void big_deliver(int seat, const unsigned char *packet) {
  int i = 0;
  while (i < P.vs_n && P.vs[i].pcb != seat) ++i;
  if (i == P.vs_n) return;
  const uint32_t raw = big_raw(i), ncnt = M32(LX_NCNT);
  memcpy(VA(raw), packet, CAR_LINK_PACKET);
  W32(raw + 0x24u, ncnt - 1u);                          /* the last of ours it has: its answer to a packet takes one frame */
  if (i >= CAR_RIVALS) return;
  W32(raw + 4u, M32(big_entry(i) + 0x280u));            /* CLinx::DriveAck's handshake, answered */
  W32(raw + 0x14u, 1u);
  for (uint32_t k = 0; k < 6; ++k) W32(raw + 0x78u + 0x44u * k + 0x30u, 0u); /* (no traffic of its own) */
  const uint32_t rx = rc_link_rx + LINK_BUF * (uint32_t)(i + 1);
  memcpy(VA(rx), VA(raw), CAR_LINK_PACKET);
  W32(rx, lx_packet_sum(VA(rx)));
}

/* CSeq::Exec after CLinx::Compensate: the further cars' packets through ReqRecv's copy and the arcade's own Compensate, three at a time in the place of
 * its three, then CLxRival::PreDrive */
static void big_receive(void) {
  const int n = P.big;
  int all_in = 1, all_late = 1;
  for (int i = 0; i < P.vs_n; ++i) {
    const uint32_t raw = big_raw(i), st = M32(raw + LX_STATE);
    all_in &= M8(raw + LX_FINISHED) != 0, all_late &= st == 5 || st == 6;
  }
  for (int i = 0; i < CAR_RIVALS; ++i) W32(big_entry(i) + LX_STATE, all_late ? 5u : 2u), W8(big_entry(i) + LX_FINISHED, (uint32_t)all_in); /* (CState waits for its three: they stand for all) */
  for (int i = CAR_RIVALS; i < P.vs_n; ++i) memcpy(VA(big_entry(i)), VA(big_raw(i)), CAR_LINK_PACKET);
  unsigned char keep[CAR_RIVALS * LX_PCB_STEP];
  memcpy(keep, VA(LX_PCB_ARRAY), sizeof keep);
  for (int b = 0; b < n; b += CAR_RIVALS) {
    const int k = n - b < CAR_RIVALS ? n - b : CAR_RIVALS;
    const uint32_t bank = big_entry(CAR_RIVALS + b);
    memcpy(VA(LX_PCB_ARRAY), VA(bank), (size_t)k * LX_PCB_STEP);
    W32(LX_N_OTHERS, (uint32_t)k);
    big_call(RCF_LINX_COMPENSATE_ADDR, 0, 0, 0, 0);
    memcpy(VA(bank), VA(LX_PCB_ARRAY), (size_t)k * LX_PCB_STEP);
  }
  memcpy(VA(LX_PCB_ARRAY), keep, sizeof keep);
  W32(LX_N_OTHERS, CAR_RIVALS);
  for (int i = CAR_RIVALS; i < P.vs_n; ++i) big_call(RCF_LXR_PREDRIVE_ADDR, 2, big_lx(i), big_entry(i) + LX_PACKET_RIVAL, 0);
}

/* CBranch::Exec. The road past a junction is not there until the way is chosen, and all have to choose the same one: BIG.jct has the ways in order, each
 * copy takes those it does not have yet (P.big_jct), and the first car over the line of the next one adds its own */
static void big_branch(void) {
  const uint32_t proc = M32(BRANCH_PROC);
  if (!proc) return;
  uint32_t state = 1;
  for (;;) {
    if (P.big_jct == BIG.n_jct) {
      /* CAreaProcessorJunction::GetDecideOdo: the areas up to the last known one, and the line in that */
      const uint32_t m = M32(MACHINE_PTR), slit = m + 0x7b4u, areas = M32(proc + 4u);
      const int last = (int)M32(proc + 8u) - 1, now = (int)M32(m + 0x940u);
      const uint32_t end = M32(areas + 4u * (uint32_t)(now < last ? last : now));
      float line = MF(slit + 0x180u);
      for (int k = now; k < last; ++k) line += MF(M32(areas + 4u * (uint32_t)k) + 0x20u);
      line += MF(end + 0x2cu);
      const uint32_t tk = M32(TIME_KEEPER_PTR);
      const float goal = MF(M32(tk + TK_ODO) + 4u * (M32(tk + TK_COUNT) - 1u)), room = 500000.0f;
      int way;
      if (goal > line - room && goal < line + room) way = (int)(M32(BRANCH_RANDOM) & 1u), W8(BRANCH_EARLY, 1); /* (the goal is at the junction: no choice to make) */
      else if (MF(m + 0x970u) > line) {
        const float left = MF(slit + 0x1c8u), side = 2.0f * (MF(slit + 0x1b8u) - left) / (MF(slit + 0x1ccu) - left) - 1.0f;
        way = MF(end + 0x30u) < side;
      } else break;
      if (BIG.n_jct == BIG_JCTS) break;
      BIG.jct[BIG.n_jct++] = (unsigned char)way;
    }
    big_call(RCF_JCT_DECIDE_ADDR, 2, proc, BIG.jct[P.big_jct++], 0);
    state = 3;
  }
  W32(BRANCH_STATE, state);
  W32(rc_link_tx + LX_BRANCH_STATE, state);
}

/* COtherGen::DriveLife (.., slit, odo[4], speed[4], pace[4], x[4]) keeps the traffic from 70 m behind to 250 m ahead of each of four cars, and lets new ones
 * in ahead of the first. The four are chosen once for all the copies: the first car, then each time the last one that still leaves no gap behind the one before.
 * shortcut: a field longer than 1.2 km has an empty road at its end, more room (the 12 of COtherGen, the four places) if that is seen to matter */
#define TRAF_REACH_MM 320000.0f
static void big_traffic(uint32_t sp) {
  const uint32_t now = M32(LX_NCNT);
  if (BIG.traf_frame != now) {
    float odo[CAR_VERSUS_MAX], speed[CAR_VERSUS_MAX], last = INFINITY;
    odo[0] = MF(M32(sp + 0xcu)), speed[0] = MF(M32(sp + 0x10u));
    for (int i = 0; i < P.vs_n; ++i) odo[i + 1] = MF(big_entry(i) + LX_ODO), speed[i + 1] = MF(big_entry(i) + LX_ODO + 4u);
    for (int k = 0; k < 4; ++k) {
      int next = -1, reach = -1;
      for (int i = 0; i <= P.vs_n; ++i) {
        if (!(odo[i] < last)) continue;
        if (next < 0 || odo[i] > odo[next]) next = i;
        if (k && odo[i] >= last - TRAF_REACH_MM && (reach < 0 || odo[i] < odo[reach])) reach = i;
      }
      if (reach >= 0) next = reach;
      if (next >= 0) BIG.traf_odo[k] = last = odo[next], BIG.traf_speed[k] = speed[next];
      else if (k) BIG.traf_odo[k] = BIG.traf_odo[k - 1], BIG.traf_speed[k] = BIG.traf_speed[k - 1]; /* (no car left: the last place twice) */
    }
    memcpy(BIG.traf_x, VA(M32(sp + 0x18u)), sizeof BIG.traf_x);
    memcpy(BIG.traf_pace, VA(M32(M32(sp + 0x14u))), sizeof BIG.traf_pace);
    BIG.traf_frame = now;
  }
  memcpy(VA(M32(sp + 0xcu)), BIG.traf_odo, sizeof BIG.traf_odo);
  memcpy(VA(M32(sp + 0x10u)), BIG.traf_speed, sizeof BIG.traf_speed);
  memcpy(VA(M32(sp + 0x18u)), BIG.traf_x, sizeof BIG.traf_x);
  memcpy(VA(P.big_pace), BIG.traf_pace, sizeof BIG.traf_pace);
  for (uint32_t k = 0; k < 4; ++k) W32(M32(sp + 0x14u) + 4u * k, P.big_pace);
}

static int big_override(uint32_t fn) {
  if (!P.big) return 0; /* (it stays set after the race) */
  const uint32_t sp = esp;
  switch (fn) {
  case RCF_OTGEN_INIT_ADDR: /* (.., int others, int place): one machine alone drives all the traffic there is */
    W32(sp + 0x14u, 0u), W32(sp + 0x18u, 0u);
    return 0;
  case RCF_OTGEN_GETLX_ADDR: /* (12 of them do not fit the packet's 6) */
    esp = sp + 4u;
    return 1;
  case RCF_OTGEN_DRIVELIFE_ADDR:
    big_traffic(sp);
    return 0;
  case RCF_LXGEN_PREPHIT_ADDR:
    for (int i = CAR_RIVALS; i < P.vs_n; ++i) big_call(RCF_LXR_PREPHIT_ADDR, 1, big_lx(i), 0, 0);
    return 0;
  case RCF_LXGEN_REGIST_ADDR:
    for (int i = CAR_RIVALS; i < P.vs_n; ++i)
      if (M8(big_lx(i) + LXR_ON)) big_call(RCF_HITDRV_REGIST_ADDR, 2, M32(sp + 8u), big_lx(i) + 0x20u, 0);
    return 0;
  case RCF_LXGEN_POST_ADDR:
    for (int i = CAR_RIVALS; i < P.vs_n; ++i) big_call(RCF_LXR_POST_ADDR, 1, big_lx(i), 0, 0), big_call(RCF_LXR_PREPBAND_ADDR, 1, big_lx(i), 0, 0);
    return 0;
  case RCF_BRANCH_EXEC_ADDR:
    big_branch();
    esp = sp + 4u;
    return 1;
  case RCF_STATE_EXEC_ADDR: { /* the race is over when one of its three others is past the goal: the first of them says so for a further one, for this frame */
    const uint32_t tk = M32(TIME_KEEPER_PTR), first = M32(big_lx(0) + 0x240u) + 0x30u;
    if (!tk || !M32(tk + TK_COUNT) || M32(STATE) >= 7) return 0;
    const float goal = MF(M32(tk + TK_ODO) + 4u * (M32(tk + TK_COUNT) - 1u));
    for (int i = CAR_RIVALS; i < P.vs_n; ++i)
      if (MF(big_entry(i) + LX_ODO) > goal) {
        if (!P.big_lent) P.big_odo0 = MF(first), P.big_lent = 1;
        WF(first, MF(big_entry(i) + LX_ODO));
        break;
      }
    return 0;
  }
  }
  return 0;
}

/* before CSeq::Init */
static void big_prepare(uint32_t cfg) {
  const int rows = (P.vs_n + 4) / 4, slot = P.vs_grid[P.vs_pcb];
  WF(cfg + CFG_DIST, MF(cfg + CFG_DIST) + GRID_MM * (float)(rows - 1 - slot / 4));
  W32(cfg + CFG_LINK_PLACE, (uint32_t)(slot & 3));
  W32(cfg + CFG_LINK_OTHERS, CAR_RIVALS);
  for (int i = 0; i < CAR_RIVALS; ++i) W32(cfg + CFG_LINK_PCB + 4u * (uint32_t)i, (uint32_t)i + 1u), W32(cfg + CFG_LINK_OTHER_PLACE + 4u * (uint32_t)i, (uint32_t)i + (i >= (slot & 3)));
  P.big_rx = rc_alloc(LINK_BUF * (uint32_t)P.vs_n);
  P.big_pace = rc_alloc(sizeof BIG.traf_pace);
  P.big_jct = P.big_lent = 0;
  rc_on_override = big_override;
}

/* after it: the further cars, as its loop makes its three (GetSettingPt of the car type and its tyres, Init, SetFirst), and longer lists for what counts them */
static void big_cars(void) {
  P.big_e = rc_alloc(LX_PCB_STEP * (uint32_t)P.big);
  P.big_lx = rc_alloc(16u * ((LXR_SIZE + 15u) / 16u) * (uint32_t)P.big);
  esp = RC_STACK_TOP - 0x1000u;
  const uint32_t band = M32(BAND_DRIVER_PTR), nb = M32(band + 0xcu), room = nb + (uint32_t)P.big, bands = rc_alloc(4u * room);
  memcpy(VA(bands), VA(M32(band)), 4u * nb);
  for (int i = CAR_RIVALS; i < P.vs_n; ++i) {
    const uint32_t lx = big_lx(i), e = big_entry(i), set = rc_alloc(0x1d0), tyre = rc_alloc(0x1c);
    for (uint32_t k = 0; k < 6; ++k) WF(tyre + 4u * k, P.vs[i].tyres[k]);
    W32(tyre + 0x18u, (uint32_t)P.vs[i].spokes);
    big_call(RCF_LXR_INIT_ADDR, 3, lx, (uint32_t)i + 1u, big_call(RCF_LXR_SETTING_ADDR, 3, set, P.vs[i].type, tyre));
    big_call(RCF_LXR_SETFIRST_ADDR, 1, lx, 0, 0);
    memcpy(VA(e), VA(LX_PCB_ARRAY), LX_PCB_STEP); /* (as CLinx::Init left the first: nothing has come yet) */
    W32(e + 0x28cu, 0u);
    W32(bands + 4u * (nb + (uint32_t)(i - CAR_RIVALS)), lx + 0x1d8u);
  }
  W32(band, bands), W32(band + 4u, rc_alloc(4u * room)), W32(band + 8u, room), W32(band + 0xcu, room);
  const uint32_t hit = M32(HIT_DRIVER_PTR);
  W32(hit, rc_alloc(4u * 64u)), W32(hit + 4u, 64u); /* (this car, 11 others, 12 of the traffic; filled anew each frame) */
}
#else
int car_versus_max(void) { return CAR_RIVALS + 1; }
static void big_deliver(int seat, const unsigned char *packet) { (void)seat, (void)packet; }
static void big_receive(void) {}
static void big_prepare(uint32_t cfg) { (void)cfg; }
static void big_cars(void) {}
#endif

/* CSeq::GetInfoRivalCarDisp of a further car: in the first one's place for the call */
static uint32_t big_disp(int i) {
  if (i < CAR_RIVALS) return call(f_8983488, 3, (uint32_t)i + 1u, P.disp, P.eff);
  const uint32_t first = M32(LX_RIVALS);
  W32(LX_RIVALS, big_lx(i));
  const uint32_t on = call(f_8983488, 3, 1u, P.disp, P.eff);
  W32(LX_RIVALS, first);
  return on;
}

/* after the arcade's frame: this car's place on the road for the ranking. All stop at the same frame, the one the first car to see the end saw it at */
static void big_step(void) {
  if (P.big_lent) WF(M32(big_lx(0) + 0x240u) + 0x30u, P.big_odo0), P.big_lent = 0;
  const uint32_t now = M32(LX_NCNT), st = M32(STATE);
  if (!BIG.end || now <= BIG.end) BIG.odo[P.vs_pcb] = MF(M32(MACHINE_PTR) + 0x970u);
  if (!BIG.end && (st == 7 || st == 8)) BIG.end = now;
}

static int big_place(void) { /* 1 first */
  int place = 1;
  for (int i = 0; i < P.vs_n; ++i) place += BIG.odo[P.vs[i].pcb] > BIG.odo[P.vs_pcb];
  return place;
}
