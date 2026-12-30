/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_OUTPUT_H
#define RX3_OUTPUT_H
/* Whether sound leaves the player, for the session log. Install before the
   audio starts; the report runs on the watcher thread. */
void rx3_output_install(uint64_t (*clock_us)(void));
void rx3_output_report(void);
void rx3_output_remove(void);
#endif
