import { afterEach, describe, expect, it, vi } from 'vitest'

import { BridgeClient, BridgeClientError, type BridgeRuntime } from './client'
import { PROTOCOL_VERSION } from './types'

interface Signal<T> {
  connect(callback: (value: T) => void): void
  disconnect(callback: (value: T) => void): void
  emit(value: T): void
}

function makeSignal<T>(): Signal<T> {
  const callbacks = new Set<(value: T) => void>()
  return {
    connect: (callback) => callbacks.add(callback),
    disconnect: (callback) => callbacks.delete(callback),
    emit: (value) => callbacks.forEach((callback) => callback(value)),
  }
}

function makeHarness(ids = ['session-1', 'request-1']) {
  const incoming = makeSignal<string>()
  const sent: string[] = []
  const native = {
    messageToFrontend: incoming,
    sendMessage(message: string) {
      sent.push(message)
      const request = JSON.parse(message) as { requestId: string; method: string; payload: Record<string, unknown> }
      if (request.method === 'system.frontendReady') {
        queueMicrotask(() => {
          incoming.emit(JSON.stringify({
            protocolVersion: PROTOCOL_VERSION,
            type: 'response',
            requestId: request.requestId,
            success: true,
            payload: { ready: true, sessionId: request.payload.sessionId },
          }))
          incoming.emit(JSON.stringify({
            protocolVersion: PROTOCOL_VERSION,
            type: 'event',
            event: 'system.statusChanged',
            payload: { status: 'ready', sessionId: request.payload.sessionId },
          }))
        })
      } else if (request.method === 'system.ping') {
        queueMicrotask(() => incoming.emit(JSON.stringify({
          protocolVersion: PROTOCOL_VERSION,
          type: 'response',
          requestId: request.requestId,
          success: true,
          payload: { pong: true, timestamp: '2026-01-01T00:00:00Z' },
        })))
      }
    },
  }
  const runtime: BridgeRuntime = {
    transport: {},
    createChannel: (_transport, ready) => ready({ objects: { donyaBridge: native } }),
  }
  const client = new BridgeClient({
    runtimeProvider: () => runtime,
    idProvider: () => ids.shift() ?? 'next-request',
    requestTimeoutMs: 20,
  })
  return { client, incoming, native, sent }
}

afterEach(() => {
  vi.useRealTimers()
})

describe('BridgeClient', () => {
  it('rejects requests before the channel is ready', async () => {
    const { client } = makeHarness()
    await expect(client.request('system.ping', {})).rejects.toMatchObject({
      code: 'BRIDGE_NOT_READY',
    })
  })

  it('initializes the session, correlates responses, and delivers session events', async () => {
    const { client, incoming, sent } = makeHarness(['session-1', 'ready-req-1', 'ping-1'])
    const event = vi.fn()
    client.onEvent('system.statusChanged', event)

    await client.connect()
    const result = await client.request('system.ping', {})

    expect(result.pong).toBe(true)
    expect(event).toHaveBeenCalledWith({ status: 'ready', sessionId: 'session-1' })
    expect(JSON.parse(sent[0]!).requestId).toBe('ready-req-1')
    expect(JSON.parse(sent[1]!).requestId).toBe('ping-1')

    incoming.emit(JSON.stringify({
      protocolVersion: PROTOCOL_VERSION,
      type: 'event',
      event: 'system.notification',
      payload: { level: 'info', message: 'stale', sessionId: 'old-session' },
    }))
    expect(event).toHaveBeenCalledTimes(1)
  })

  it('surfaces structured native errors and times out unanswered requests', async () => {
    const { client, incoming } = makeHarness(['session-1', 'ready-req-1', 'failure-1', 'timeout-1'])
    await client.connect()
    const failed = client.request('system.ping', {})
    incoming.emit(JSON.stringify({
      protocolVersion: PROTOCOL_VERSION,
      type: 'response',
      requestId: 'failure-1',
      success: false,
      error: { code: 'INVALID_ARGUMENT', message: 'Bad request.' },
    }))
    await expect(failed).rejects.toBeInstanceOf(BridgeClientError)
    await expect(failed).rejects.toMatchObject({ code: 'INVALID_ARGUMENT' })
    await expect(client.request('system.getInfo', {})).rejects.toMatchObject({
      code: 'REQUEST_TIMEOUT',
    })
  })

  it('rejects responses using a different protocol version', async () => {
    const { client, incoming } = makeHarness(['session-1', 'ready-req-1', 'version-1'])
    await client.connect()
    const request = client.request('system.ping', {})
    incoming.emit(JSON.stringify({
      protocolVersion: PROTOCOL_VERSION + 1,
      type: 'response',
      requestId: 'version-1',
      success: true,
      payload: { pong: true, timestamp: '2026-01-01T00:00:00Z' },
    }))
    await expect(request).rejects.toMatchObject({ code: 'UNSUPPORTED_PROTOCOL_VERSION' })
  })

  it('does not connect twice and disconnects its message listener on close', async () => {
    const { client, incoming, sent } = makeHarness(['session-1', 'ready-req-1'])
    const notification = vi.fn()
    client.onEvent('system.notification', notification)
    await client.connect()
    await client.connect()
    expect(sent).toHaveLength(1)
    expect(client.connectionState).toBe('connected')
    client.close()
    expect(client.connectionState).toBe('disconnected')
    incoming.emit(JSON.stringify({
      protocolVersion: PROTOCOL_VERSION,
      type: 'event',
      event: 'system.notification',
      payload: { level: 'info', message: 'late', sessionId: 'session-1' },
    }))
    expect(notification).not.toHaveBeenCalled()
  })
})
