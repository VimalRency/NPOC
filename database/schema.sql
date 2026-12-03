PRAGMA foreign_keys=ON;
CREATE TABLE IF NOT EXISTS companies(id INTEGER PRIMARY KEY,name TEXT UNIQUE,token TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS goods(id INTEGER PRIMARY KEY,company INTEGER REFERENCES companies(id),name TEXT NOT NULL,price INTEGER CHECK(price>0),launch TEXT DEFAULT CURRENT_DATE);
CREATE TABLE IF NOT EXISTS batches(id INTEGER PRIMARY KEY,product INTEGER REFERENCES goods(id),stock INTEGER CHECK(stock>=0),expiry TEXT NOT NULL, recalled INTEGER DEFAULT 0);
CREATE TABLE IF NOT EXISTS offers(product INTEGER PRIMARY KEY REFERENCES goods(id),percent INTEGER CHECK(percent BETWEEN 0 AND 80),until TEXT);
CREATE TABLE IF NOT EXISTS purchases(id INTEGER PRIMARY KEY,owner TEXT,total INTEGER,status TEXT,method TEXT,created INTEGER DEFAULT (CAST(strftime('%s','now') AS INTEGER)));
CREATE TABLE IF NOT EXISTS lines(order_id INTEGER REFERENCES purchases(id),batch INTEGER REFERENCES batches(id),qty INTEGER,unit INTEGER);
CREATE VIEW IF NOT EXISTS available AS SELECT b.id,b.product,g.name,b.stock,b.expiry,g.price, max(CASE WHEN julianday(b.expiry)-julianday(date('now'))<=3 THEN 50 WHEN julianday(b.expiry)-julianday(date('now'))<=7 THEN 35 WHEN julianday(b.expiry)-julianday(date('now'))<=15 THEN 20 WHEN julianday(b.expiry)-julianday(date('now'))<=30 THEN 10 ELSE 0 END,CASE WHEN g.launch>=date('now','-7 days') THEN 20 ELSE 0 END,coalesce(o.percent,0)) discount FROM batches b JOIN goods g ON g.id=b.product LEFT JOIN offers o ON o.product=g.id AND o.until>=date('now') WHERE b.recalled=0 AND b.expiry>date('now','+1 day') AND b.stock>0;

-- Durable order timeline, recorded in the same transaction as each state change.
CREATE TABLE IF NOT EXISTS order_history(id INTEGER PRIMARY KEY, order_id INTEGER NOT NULL REFERENCES purchases(id), status TEXT NOT NULL, at INTEGER NOT NULL DEFAULT (CAST(strftime('%s','now') AS INTEGER)));
CREATE TRIGGER IF NOT EXISTS history_create AFTER INSERT ON purchases BEGIN INSERT INTO order_history(order_id,status) VALUES(NEW.id,NEW.status); END;
CREATE TRIGGER IF NOT EXISTS history_change AFTER UPDATE OF status ON purchases WHEN OLD.status<>NEW.status BEGIN INSERT INTO order_history(order_id,status) VALUES(NEW.id,NEW.status); END;
CREATE INDEX IF NOT EXISTS history_order ON order_history(order_id,id);
CREATE INDEX IF NOT EXISTS batches_product ON batches(product,expiry);
CREATE INDEX IF NOT EXISTS purchases_owner ON purchases(owner,id);

CREATE TABLE IF NOT EXISTS carts(owner TEXT NOT NULL, product INTEGER REFERENCES goods(id), qty INTEGER NOT NULL CHECK(qty BETWEEN 1 AND 100), PRIMARY KEY(owner,product));
