// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * fwx_compat.h - 新内核兼容层
 *
 * 背景：
 *   Linux 6.14 之后 strncpy() 已从内核中移除（更早的版本虽保留但已标记
 *   deprecated）。本模块是老代码，大量使用 strncpy()，在 OpenWrt 25.12 /
 *   Linux 7.x 的新工具链下会直接报：
 *       error: implicit declaration of function 'strncpy'
 *                             [-Wimplicit-function-declaration]
 *   即使加 -Wno-error=implicit-function-declaration 强行编过，链接阶段也会
 *   因为内核里没有 strncpy 符号而报 undefined symbol。
 *
 * 做法：
 *   在本模块内部提供一份语义与 strncpy() 完全一致的实现，所有调用点改为
 *   fwx_strncpy()。这样不再依赖内核是否提供 strncpy，新老内核都能编。
 */
#ifndef __FWX_COMPAT_H__
#define __FWX_COMPAT_H__

#include <linux/types.h>
#include <linux/string.h>

/*
 * 与 strncpy() 语义一致：
 *   - 最多拷贝 count 字节；
 *   - 遇到 src 的 '\0' 提前结束，剩余字节补 '\0'；
 *   - dst 不保证以 '\0' 结尾（count 用尽且 src 更长时），调用点自行处理。
 */
static inline void fwx_strncpy(char *dst, const char *src, size_t count)
{
	size_t i = 0;

	if (!dst || count == 0)
		return;

	if (!src) {
		dst[0] = '\0';
		return;
	}

	while (i < count && src[i] != '\0') {
		dst[i] = src[i];
		i++;
	}

	while (i < count)
		dst[i++] = '\0';
}

#endif /* __FWX_COMPAT_H__ */
