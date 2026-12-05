# SDD ledger — plan: docs/superpowers/plans/2026-12-03-retro-dock-plan.md
Ruling: lam tai cho tren nhanh retro-dock, khong worktree — mot board, mot cong serial — it rui ro.
Nguong han muc: dung truoc khi giao task neu 5h >= 75% hoac tuan >= 85%. Model sonnet (5.5), effort high.
| Cap/task | Kiem | Ket qua |
|---|---|---|
| 1-6 | partitions.csv | khop |
| 2-5 | mockup -> ui | Task 5 cho nguoi dung duyet |
| 3-4,3-5 | cleanText, bo ky tu font | khop |
| 4-5,4-6 | Model/Settings/Key | khop |
| 5-6 | uiInit/uiSync | khop |
| tung task 1..6 | test vs code | 1 can mat khau Wi-Fi tu nguoi dung; con lai khop |
Ruling: Wi-Fi Task 1 nhap bang script getpass do nguoi dung tu chay; phan khong Wi-Fi do truoc — khong doi nguoi.
Ruling: Task 3,4 duoc lam truoc khi mockup duyet; Task 5 thi khong.
Task 1: minor (deferred): xoa mat khau Wi-Fi trong NVS namespace spike truoc firmware that; PANIC_RE bat ca chu "panic" trong JSON; chua biet stack https khi TLS.
Task 1: Ruling: doi bang phan vung — bo zb_storage/zb_fct (core 4.0.0 khong dung), chuyen nvs sang 0xFD0000 dai 0x20000 (128 KB) — 20 KB khong chac du 10 thiet bi Zigbee — neu sai: nap lai bang cu.
Task 1: buoc 30 phut co Wi-Fi cho nguoi dung nhap mat khau (ruling san), khong chan Task 2-4.
Task 1: fix round 1/5 (3 addressed, 0 open; commits 698e2af..674d4d3)
Task 1: minor (deferred): measure.py dem ca evt:error cua lenh Serial; nhan "init_errors" hoi lech.
Task 1: complete (commits 962631f..674d4d3, review clean). CON NO: chay 30 phut co Wi-Fi + HTTPS, cho nguoi dung nhap mat khau.
Task 2: dispatched, BASE 674d4d3 (5h 45%, tuan 7%)
Task 1: Wi-Fi: mang thu nhat that bai 2 lan (ma 0/36), mang thu hai noi duoc nhung cham (disc 23 lan truoc khi len); HTTPS 200 ok, min heap 77064. measure 30 phut dang chay, log spike30.log
Task 2: implementer xong 6b30c7b, dang soat; da gui anh cho nguoi dung duyet (CHUA duyet). 5h 68%, lam moi 16:00Z.
Task 2: review = Needs fixes. Open: (1) nguoi gui dai chi doc duoc qua marquee, khong duoc kiem; (2) marquee ping-pong khac LVGL circular.
Task 2: Ruling: nguoi gui dai xuong dong du, nam o dau vung cuon cua man chi tiet; ten app dai dung chay mot chieu dung kieu LVGL SCROLL_CIRCULAR; sua luon dau chu hoa hut 1,5 px va khe giua ten app va gio; verify.py kiem cuoi marquee — spec muc 4 doi hien du — sai thi sua lai mockup.
Task 2: fix round 1 gop voi y kien nguoi dung, giao SAU khi han 5h lam moi (23:00 gio VN).
Task 1: do 30 phut PASS (min 76884, https 59/59, 0 reset) commit 433c360. XONG HAN. Chang 3: dieu tra noi Wi-Fi cham/that bai.
2026-12-03 toi: nguoi dung nghi, mai lam tiep. Hen 23:01 da huy. Viec dau tien: Task 2 fix round 1 (BASE 6b30c7b), chua giao. Anh mockup da chep vao thu muc nay. Xem 'Lam tiep tu day' trong context.md.
2026-12-05: xoay man setRotation(3) commit 158f901. Task 3 dispatched BASE 158f901 (5h 4%, tuan 18%).
Task 3: complete (commits 158f901..ce2859d, review clean)
Task 3: minor (deferred): vector 4 byte/ky tu khong gioi han -> caller phai cap do dai (Task 4/6); run.sh comment sai, assert mat khi NDEBUG; chua dem 134 chu bang assert; U+3000/2028 bi bo thay vi thanh space; \r le bi bo.
Task 2: fix round 1 dispatched (FIX_BASE 6b30c7b; HEAD hien tai ce2859d).
Task 2: fix round 1/5 (4 addressed, 0 open; commit 2de3e9e). Review clean. CON CHO NGUOI DUNG DUYET (anh da gui 2026-12-05).
Task 2: minor (deferred): MQ_JS tu dat translateX roi tu kiem (khong bat --d sai); test am khong giu lai; font 600 11px can file rieng o Task 5; nguoi gui va noi dung khong co vach ngan.
Task 4: dispatched BASE 2de3e9e (5h 19%, tuan 20%). Ruling: them itemCount; trang vong tron; addNote cap 32/64/1024 qua cleanText.
Task 4: complete (commits 2de3e9e..0265f38, review clean)
Task 4: minor (deferred): run.sh link moi src/*.cpp -> PHAI sua truoc khi them board/ui (Task 5); random test chi kiem bat bien yeu; UI phai clamp sel khi doi itemCount; addNote giu n.at cua caller.
2026-12-05: nguoi dung CHUA UNG app PC ("van AI slop"). Dock mockup chua duyet. Dang hoi huong A (giong Forest) / B (do vat retro) / C (giay toi gian).
Task 2: nguoi dung chon huong A (giong Forest) cho app PC; giao lam lai app.html BASE 0265f38 (5h 22%).
Task 2: app lam lai huong Forest commit 78f5801, da gui anh; CHUA soat doc lap (doi nguoi dung y kien truoc).
Task 2: nguoi dung UNG app huong Forest; yeu cau: bo goc it tron hon + co che doi anh nen app (them vao spec muc 5). Da giao sua.
Task 2: bo goc + anh nen commit 28b1e5a, da gui anh.
Task 2: them app thong bao commit b310421, da gui anh. Nit: tieu de 'App da tung gui thong bao' khong con dung khi co app them tay.
2026-12-05: NGUOI DUNG DUYET CA HAI MOCKUP (dock 2de3e9e, app b310421). Ruling: doi tieu de thanh 'App duoc gui len dock' khi lam app that.
Task 5: dispatched BASE b310421 (5h 46%, tuan 24%). Song song: soat app redesign 0265f38..b310421.
Task 2 (app): review Needs fixes: 4 Important (khoi phuc anh nguoi dung, luu cu/that bai im lang, esc() thieu nhay -> chen thuoc tinh, ro ri object URL). Fix round 1 dispatched. Ruling: app them tay mac dinh BAT; cap nhat khoi Hinh thuc trong spec.
Task 2: app fix round 1/5 (6 addressed, 0 open; commit e434dae). Task 2 COMPLETE (commits 674d4d3..e434dae, review clean, nguoi dung duyet ca hai).
Task 2: minor (deferred): thong bao "Anh lon" sai cho loi giai ma; test escape chi o danh sach app; RetroBg.set la hook test; DATA.* that phai escape.
Task 5: implementer xong c108945 (render 12326 kiem tra 0 loi, font 46 KB, compile board ok, chua nap). CHUA SOAT: 5h 71% -> dung, cho lam moi (12:30 gio VN 2026-12-05). Diff de soat: review-task5.diff (b310421..c108945, firmware+tests; nhieu dong la font).
Task 5 luu y cho Task 6: uiSync(Model&) khong const; Model them detail/scroll/scrollMax/Env; Notification.at = phut trong ngay; m.temp la so DHT tho (UI cong tempOffset); flush RGB565 swap la viec Task 6; UI dung lai ca cay khi doi -> do heap/thoi gian tren board.
2026-12-05: nguoi dung UNG giao dien that Task 5 (anh dung tren may). Cho han 5h lam moi roi soat Task 5 + Task 6.
Task 5: complete (commits b310421..c108945, review clean). Ruling: chap nhan uiSync(Model&) khong const.
Task 5: minor (deferred -> Task 6): signature() bam ca temp/hum moi trang -> dung lai cay, la roi nhay pha; '...' thay '…'; Env (wx.city, desc, ten thiet bi) phai qua cleanText truoc khi vao Model; test note 40 ky tu bo qua addNote; xoa LV_USE_CUSTOM_FONT_DEFAULT (macro khong ton tai); ghi chu now khong dung trong uiSync.
2026-12-05: DUNG theo yeu cau nguoi dung sau Task 5 (5h ~75%). Tiep: Task 6.
2026-12-05 (phien cloud, khong co board): them chang 7 ESP-NOW vao spec/lo trinh (nguoi dung dong y), Zigbee -> 8, Windows -> 9.
Task 6: buoc 1-4 lam trong phien cloud, Claude tu lam (khong subagent). Them src/keys, src/proto, src/settings, src/board, src/app; retro.ino chi goi appSetup/appLoop.
Task 6: test host: settings 39, keys 20, proto 82 kiem tra DAT; render 64 anh 0 loi. Bien dich arduino-esp32 4.0.0 sach: app 627 KB, RAM tinh 30,8 KB. tests/device chay voi gia lap (proto.cpp qua pty): 8 dat, 3 bo qua (reset, DHT).
Task 6: da xu ly 2 viec Task 5 de lai: signature chi bam nhiet/am o Trang chu (khong dung lai cay o man cho), xoa LV_USE_CUSTOM_FONT_DEFAULT. Con de lai: Env qua cleanText (chang 3), '...' -> '…'.
Task 6: CON LAI (can board): nap, pytest tests/device, do heap/uiUs/drawUs, nguoi dung xac nhan (buoc 6), xoa spike_radio (buoc 7). Chua co ai soat doc lap code Task 6.
