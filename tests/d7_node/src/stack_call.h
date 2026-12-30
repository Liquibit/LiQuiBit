/*
 * Copyright (c) 2026 LiQuiBit
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef D7_NODE_TEST_STACK_CALL_H_
#define D7_NODE_TEST_STACK_CALL_H_

/* Run a function on the Sub-IoT thread, which owns the stack, and wait for its end */
void run_on_stack(void (*fn)(void));

#endif /* D7_NODE_TEST_STACK_CALL_H_ */
