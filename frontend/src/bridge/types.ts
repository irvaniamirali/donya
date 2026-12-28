export const PROTOCOL_VERSION = 1 as const

export type ConnectionState = 'disconnected' | 'connecting' | 'connected' | 'error'

export interface SystemInfo {
  applicationName: string
  applicationVersion: string
  nativeBuildVersion: string
  protocolVersion: number
  qtVersion: string
  developmentMode: boolean
}

export interface SystemCapabilities {
  methods: string[]
  events: string[]
}

export interface SystemEventPayload {
  'system.statusChanged': {
    status: 'ready'
    sessionId: string
  }
  'system.notification': {
    level: 'info' | 'warning' | 'error'
    message: string
    sessionId: string
  }
}

export interface RequestPayloads {
  'system.ping': Record<string, never>
  'system.getInfo': Record<string, never>
  'system.getCapabilities': Record<string, never>
  'system.frontendReady': { sessionId: string }
}

export interface ResponsePayloads {
  'system.ping': { pong: true; timestamp: string }
  'system.getInfo': SystemInfo
  'system.getCapabilities': SystemCapabilities
  'system.frontendReady': { ready: true; sessionId: string }
}

export type BridgeMethod = keyof RequestPayloads
export type BridgeEvent = keyof SystemEventPayload

export interface BridgeErrorData {
  code: string
  message: string
}

export type NativeRequest = {
  protocolVersion: typeof PROTOCOL_VERSION
  type: 'request'
  requestId: string
  method: BridgeMethod
  payload: Record<string, unknown>
}

export type NativeResponse =
  | {
      protocolVersion: typeof PROTOCOL_VERSION
      type: 'response'
      requestId: string
      success: true
      payload: Record<string, unknown>
    }
  | {
      protocolVersion: typeof PROTOCOL_VERSION
      type: 'response'
      requestId: string
      success: false
      error: BridgeErrorData
    }

export interface NativeEvent {
  protocolVersion: typeof PROTOCOL_VERSION
  type: 'event'
  event: string
  payload: Record<string, unknown>
}
