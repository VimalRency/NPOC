# NetCart 4.0 — unified CLI store
C/Linux, TLS TCP 7443, UDP discovery 7444, multicast 7445, embedded SQLite. All commands (with or without the optional V2 prefix) use the same goods, batches, purchases and cart tables. Legacy tables in an existing database are left untouched but are no longer used; legacy orders and products are not migrated. Back up store.db and its WAL/SHM after stopping the old server. Fresh installs seed three products. Copy existing database only if you want to retain V2 records.

## Build and run
Install gcc, make, openssl-devel, sqlite-devel and python3 if needed. Run `make`, `make cert`, then `NETCART_ADMIN='NetCart@2026' ./server`. In two other terminals run `./client 127.0.0.1` or `./client --discover`. For remote clients copy only cert.pem, not key.pem. Demo credentials are not production credentials.

## Customer commands
```
SESSION
LIST
SEARCH Bread
ADD 1 2
ADD 2 2
CART
CHECKOUT DEMO
PAY 1 SUCCESS
ORDERS
TRACK 1
```
Use actual returned order IDs. Prices are paise. LIST columns: batch ID, product ID, name, stock, expiry, base price, discount percent, final price. CART columns: product ID, name, requested quantity, eligible stock. Final price is calculated at checkout using FEFO across batches; cart does not reserve stock. Checkout atomically reserves all items or rolls back and retains cart. Other commands: UPDATE id qty, REMOVE id, CLEAR, CHECKOUT COD, BUY (COD alias), ORDER id qty DEMO/COD, PAY id FAIL, CANCEL id, RESUME token. Save session token privately to recover cart and orders. Payment is simulated; pending orders time out after five minutes. Cart limit 50 distinct products, 100 units each.

## Company and admin
Reconnect in third terminal. COMPANY company-demo-2026; PRODUCT 10000 Orange Juice; BATCH product_id 50 YYYY-MM-DD (future date); OFFER product_id 30 5; REPORT; RECALL batch_id. Admin: AUTH NetCart@2026; ALL; RISK; SHIP order_id PACKED; SHIP order_id SHIPPED; SHIP order_id DELIVERED. Use actual IDs. PING, STATS, QUIT are available. Run ./client --events from shell for advisory multicast events.

## Tests
Run make cert then make test with no server running. Four suites exercise TLS, unified carts, multi-product checkout, rollback, payment, concurrent purchases, history, compatibility and persistence. No actual payment gateway is connected. Existing V2 session tokens remain usable. Red Hat deployment and UDP behavior depend on local environment and firewall.

## Numbered menu interface
The client displays a grouped menu after connecting. Enter `1` to create a session, `2` to list products, `3` to search, `5` to add to cart, `8` to view cart, `10` to checkout, or `0` to quit. Options requiring arguments prompt for them (space-separated where applicable). Enter `M` to redisplay the menu. All original text commands and the optional V2 prefix remain supported. Command keywords, payment methods, payment outcomes and shipping statuses are case-insensitive; product names are preserved and search is case-insensitive for the existing SQLite ASCII matching. Authentication and session tokens must be entered exactly. The server retains its original authorization rules. The menu does not change network protocols or database schema. Five test suites now run via `make test`.
# NPOC
# NPOC
