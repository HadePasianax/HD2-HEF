# Local samples and purchases

[Read balances on the ship with key 4](../examples/README.md) · [Purchase implementation](../examples/purchase.h) · [Offline checks](../examples/test_purchase.c) · [API signatures](API.md)

HEF restores the current player's local balance into the native session inventory. The ordinary UI reflects that inventory. Disabling HEF stops restoring the custom balance. Nothing here writes a teammate's wallet or saves to a backend.

## Before quoting a price

Initialize HefSampleJournal with size set to sizeof the struct. sample_journal returns 1 when it copies the snapshot. Check enabled, storage and startup separately. Startup 0 waits for a stable inventory (allow at least two seconds), 1 permits writes and 2 blocks them. A read during startup may still show the previous native value. Wait before displaying a spendable balance.

Call samples with HEF_SAMPLE_READ, a valid tier, two zeroes and a HefSamples output. It returns all three counts. HEF_COMMON, HEF_RARE and HEF_SUPER index arrays in that order. Caps are 500, 250 and 100. For writes, pass the exact observed balance of that tier as expected. ADD and SPEND take unsigned amounts. SET takes the desired final balance. Prefix each operation with HEF_SAMPLE_.

| Result | What to do |
|---|---|
| 1 OK | Use the verified output. A no-op can succeed. Grant the purchase once. |
| 0 UNAVAILABLE | Wait for inventory or restoration. Check enabled and hooks before offering another attempt. |
| −1 RANGE | Check tier, output, cap and available funds. Do not silently change the price. |
| −2 UNVERIFIED | The native write may have happened. Freeze the transaction and reconcile before another attempt. |
| −3 STALE | Someone changed the balance. Read again and present a new quote. |

## A one-sample unlock

Follow `purchase`. It checks the existing pass first, reads the current common balance and spends one against that quote. A second click after success returns the pass without charging again. The example remembers uncertainty until process exit. Run the default example build to test with a fake wallet. See [real debit precautions](../examples/README.md) before enabling spending.

For a permanent item, save a unique purchase ID and pending state in your mod before charging. Mark fulfillment after verified success. On restart, review pending purchases before permitting another debit. HEF cannot atomically commit your entitlement and the wallet. Multiple tier debits are separate transactions.

## Journal and recovery

Use current for the observed balance and earned/spent for changes. Compare awarded, credited and uncredited to diagnose mission rewards at cap. Uncredited samples are not spendable. Check add_hook and remove_hook for native observation coverage. Entries and pending describe journal activity. A pending change can appear in the UI before reaching disk.

HEF batches ordinary updates on a roughly ten-second interval and flushes at checkpoints including HEF spending and normal shutdown. A forced exit risks queued updates. The 64 KiB queue and 256 KiB journal limit make this unsuitable as a permanent purchase ledger. Close the game and back up both files in the [profile directory](../README.md#local-data-and-removal) together. Keep storage slots distinct.

sample_enable takes 0 or 1 and changes the framework for **all consumers** this session. Disabling attempts a flush and leaves native balances in place. Hide your own controls with your own flag. samples_persistent is reserved and returns −4.
