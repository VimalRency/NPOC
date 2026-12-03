INSERT OR IGNORE INTO companies VALUES(1,'Demo Foods','company-demo-2026');
INSERT OR IGNORE INTO goods VALUES(1,1,'Rice 5kg',35000,date('now','-30 days')),(2,1,'Fresh Bread',6000,date('now','-30 days')),(3,1,'Mango Juice',10000,date('now'));
INSERT OR IGNORE INTO batches VALUES(1,1,20,date('now','+90 days'),0),(2,2,30,date('now','+5 days'),0),(3,3,40,date('now','+60 days'),0);
