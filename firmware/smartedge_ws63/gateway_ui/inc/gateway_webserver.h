/**
 * @file   gateway_webserver.h
 * @brief  轻量HTTP服务器 — 内网浏览器控制
 *
 * 基于BSD Socket API, 无需外部依赖。
 * WiFi连接后启动, 监听80端口, 提供:
 *   GET  /           → 控制面板HTML
 *   GET  /api/status → 系统状态JSON
 *   POST /api/light  → 照明控制
 *   POST /api/relay  → 继电器控制
 *   POST /api/scene  → 场景执行
 *   GET  /api/env    → 环境数据
 */

#ifndef GATEWAY_WEBSERVER_H
#define GATEWAY_WEBSERVER_H

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 启动HTTP服务器任务
 * @param port 监听端口 (默认80)
 * @return ERRCODE_SUCC
 */
errcode_t gateway_webserver_start(uint16_t port);

/**
 * @brief 停止HTTP服务器
 */
void gateway_webserver_stop(void);

#ifdef __cplusplus
}
#endif

#endif /* GATEWAY_WEBSERVER_H */
