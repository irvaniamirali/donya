import {
  PROTOCOL_VERSION,
  type BridgeErrorData,
  type BridgeEvent,
  type BridgeMethod,
  type ConnectionState,
  type NativeEvent,
  type NativeResponse,
  type RequestPayloads,
  type ResponsePayloads,
  type SystemEventPayload,
} from './types'

const REQUEST_TIMEOUT_MS = 5_000
const CONNECTION_TIMEOUT_MS = 5_000

interface QtSignal<T> {
  connect(callback: (value: T) => void): void
  disconnect(callback: (value: T) => void): void
}

interface NativeBridgeObject {
  sendMessage(serializedMessage: string): void
  messageToFrontend: QtSignal<string>
}

interface QtWebChannel {
  objects: Record<string, NativeBridgeObject>
}

export interface BridgeRuntime {
  transport: unknown
  createChannel(transport: unknown, ready: (channel: QtWebChannel) => void): void
}

interface PendingRequest {
  timer: ReturnType<typeof setTimeout>
  resolve(payload: unknown): void
  reject(error: BridgeClientError): void
}

export class BridgeClientError extends Error {
  readonly code: string

  constructor(error: BridgeErrorData) {
    super(error.message)
    this.name = 'BridgeClientError'
    this.code = error.code
  }
}

function createRequestId(): string {
  const cryptoApi = globalThis.crypto
  if (!cryptoApi?.getRandomValues) {
    throw new BridgeClientError({
      code: 'INTERNAL_ERROR',
      message: 'A secure request identifier could not be generated.',
    })
  }

  const bytes = cryptoApi.getRandomValues(new Uint8Array(16))
  bytes[6] = (bytes[6]! & 0x0f) | 0x40
  bytes[8] = (bytes[8]! & 0x3f) | 0x80
  const hex = [...bytes].map((byte) => byte.toString(16).padStart(2, '0'))
  return `${hex.slice(0, 4).join('')}-${hex.slice(4, 6).join('')}-${hex.slice(6, 8).join('')}-${hex.slice(8, 10).join('')}-${hex.slice(10).join('')}`
}

function browserRuntime(): BridgeRuntime {
  const runtimeWindow = window as Window & {
    qt?: { webChannelTransport?: unknown }
    QWebChannel?: new (
      transport: unknown,
      ready: (channel: QtWebChannel) => void,
    ) => unknown
  }

  if (!runtimeWindow.qt?.webChannelTransport || !runtimeWindow.QWebChannel) {
    throw new BridgeClientError({
      code: 'BRIDGE_NOT_READY',
      message: 'The native bridge is not available yet.',
    })
  }

  return {
    transport: runtimeWindow.qt.webChannelTransport,
    createChannel(transport, ready) {
      new runtimeWindow.QWebChannel!(transport, ready)
    },
  }
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value)
}

function parseResponse(value: unknown): NativeResponse | undefined {
  if (!isRecord(value)
    || value.protocolVersion !== PROTOCOL_VERSION
    || value.type !== 'response'
    || typeof value.requestId !== 'string'
    || typeof value.success !== 'boolean') {
    return undefined
  }

  if (value.success && isRecord(value.payload)) {
    return value as NativeResponse
  }
  if (!value.success && isRecord(value.error)
    && typeof value.error.code === 'string'
    && typeof value.error.message === 'string') {
    return value as NativeResponse
  }
  return undefined
}

function parseEvent(value: unknown): NativeEvent | undefined {
  if (!isRecord(value)
    || value.protocolVersion !== PROTOCOL_VERSION
    || value.type !== 'event'
    || typeof value.event !== 'string'
    || !isRecord(value.payload)) {
    return undefined
  }
  return {
    protocolVersion: PROTOCOL_VERSION,
    type: 'event',
    event: value.event,
    payload: value.payload,
  }
}

export class BridgeClient {
  private readonly runtimeProvider: () => BridgeRuntime
  private readonly idProvider: () => string
  private readonly requestTimeoutMs: number
  private readonly connectionTimeoutMs: number
  private readonly pending = new Map<string, PendingRequest>()
  private readonly stateListeners = new Set<(state: ConnectionState) => void>()
  private readonly eventListeners = new Map<BridgeEvent, Set<(payload: never) => void>>()
  private nativeBridge: NativeBridgeObject | undefined
  private messageHandler: ((message: string) => void) | undefined
  private connectionPromise: Promise<void> | undefined
  private state: ConnectionState = 'disconnected'
  private sessionId: string | undefined
  private connectionGeneration = 0

  constructor(options: {
    runtimeProvider?: () => BridgeRuntime
    idProvider?: () => string
    requestTimeoutMs?: number
    connectionTimeoutMs?: number
  } = {}) {
    this.runtimeProvider = options.runtimeProvider ?? browserRuntime
    this.idProvider = options.idProvider ?? createRequestId
    this.requestTimeoutMs = options.requestTimeoutMs ?? REQUEST_TIMEOUT_MS
    this.connectionTimeoutMs = options.connectionTimeoutMs ?? CONNECTION_TIMEOUT_MS
  }

  get connectionState(): ConnectionState {
    return this.state
  }

  onStateChange(listener: (state: ConnectionState) => void): () => void {
    this.stateListeners.add(listener)
    listener(this.state)
    return () => this.stateListeners.delete(listener)
  }

  onEvent<K extends BridgeEvent>(
    event: K,
    listener: (payload: SystemEventPayload[K]) => void,
  ): () => void {
    let listeners = this.eventListeners.get(event)
    if (!listeners) {
      listeners = new Set()
      this.eventListeners.set(event, listeners)
    }
    listeners.add(listener as (payload: never) => void)
    return () => {
      listeners?.delete(listener as (payload: never) => void)
      if (listeners?.size === 0) this.eventListeners.delete(event)
    }
  }

  async connect(): Promise<void> {
    if (this.connectionPromise) return this.connectionPromise
    if (this.state === 'connected' && this.sessionId) return

    this.setState('connecting')
    const generation = this.connectionGeneration
    const attempt = this.openSession(generation)
    this.connectionPromise = attempt
    try {
      await attempt
    } catch (error) {
      if (generation === this.connectionGeneration) {
        if (this.messageHandler && this.nativeBridge) {
          this.nativeBridge.messageToFrontend.disconnect(this.messageHandler)
        }
        this.messageHandler = undefined
        this.nativeBridge = undefined
        this.sessionId = undefined
        this.setState('error')
      }
      throw error
    } finally {
      if (this.connectionPromise === attempt) this.connectionPromise = undefined
    }
  }

  request<K extends BridgeMethod>(
    method: K,
    payload: RequestPayloads[K],
  ): Promise<ResponsePayloads[K]> {
    if (this.state !== 'connected' || !this.nativeBridge) {
      return Promise.reject(new BridgeClientError({
        code: 'BRIDGE_NOT_READY',
        message: 'Wait for the native bridge to connect before sending requests.',
      }))
    }

    const requestId = this.idProvider()
    const message = JSON.stringify({
      protocolVersion: PROTOCOL_VERSION,
      type: 'request',
      requestId,
      method,
      payload,
    })

    return new Promise<ResponsePayloads[K]>((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pending.delete(requestId)
        reject(new BridgeClientError({
          code: 'REQUEST_TIMEOUT',
          message: `The native request '${method}' timed out.`,
        }))
      }, this.requestTimeoutMs)

      this.pending.set(requestId, {
        timer,
        resolve: (value) => resolve(value as ResponsePayloads[K]),
        reject,
      })

      try {
        this.nativeBridge!.sendMessage(message)
      } catch {
        clearTimeout(timer)
        this.pending.delete(requestId)
        reject(new BridgeClientError({
          code: 'INTERNAL_ERROR',
          message: 'The native bridge could not send the request.',
        }))
      }
    })
  }

  close(): void {
    this.connectionGeneration += 1
    this.connectionPromise = undefined
    if (this.messageHandler && this.nativeBridge) {
      this.nativeBridge.messageToFrontend.disconnect(this.messageHandler)
    }
    this.messageHandler = undefined
    this.nativeBridge = undefined
    this.sessionId = undefined
    for (const [requestId, pending] of this.pending) {
      clearTimeout(pending.timer)
      pending.reject(new BridgeClientError({
        code: 'BRIDGE_NOT_READY',
        message: 'The native bridge connection was closed.',
      }))
      this.pending.delete(requestId)
    }
    this.setState('disconnected')
  }

  private async openSession(generation: number): Promise<void> {
    const runtime = this.runtimeProvider()
    const channel = await new Promise<QtWebChannel>((resolve, reject) => {
      const timer = setTimeout(() => {
        reject(new BridgeClientError({
          code: 'REQUEST_TIMEOUT',
          message: 'The native bridge did not initialize in time.',
        }))
      }, this.connectionTimeoutMs)
      try {
        runtime.createChannel(runtime.transport, (readyChannel) => {
          clearTimeout(timer)
          resolve(readyChannel)
        })
      } catch {
        clearTimeout(timer)
        reject(new BridgeClientError({
          code: 'BRIDGE_NOT_READY',
          message: 'The native WebChannel could not be initialized.',
        }))
      }
    })

    if (generation !== this.connectionGeneration) {
      throw new BridgeClientError({
        code: 'BRIDGE_NOT_READY',
        message: 'The native bridge connection was closed before initialization.',
      })
    }

    const nativeBridge = channel.objects.donyaBridge
    if (!nativeBridge?.messageToFrontend || typeof nativeBridge.sendMessage !== 'function') {
      throw new BridgeClientError({
        code: 'BRIDGE_NOT_READY',
        message: 'The native bridge does not expose the expected protocol endpoint.',
      })
    }

    this.nativeBridge = nativeBridge
    this.messageHandler = (message) => this.receive(message)
    nativeBridge.messageToFrontend.connect(this.messageHandler)
    this.setState('connected')

    const sessionId = this.idProvider()
    this.sessionId = sessionId
    const ready = await this.request('system.frontendReady', { sessionId })
    if (!ready.ready || ready.sessionId !== sessionId) {
      throw new BridgeClientError({
        code: 'INTERNAL_ERROR',
        message: 'The native bridge returned an invalid frontend-ready response.',
      })
    }
    if (generation !== this.connectionGeneration) {
      throw new BridgeClientError({
        code: 'BRIDGE_NOT_READY',
        message: 'The native bridge connection was closed during initialization.',
      })
    }
  }

  private receive(serializedMessage: string): void {
    let value: unknown
    try {
      value = JSON.parse(serializedMessage) as unknown
    } catch {
      return
    }

    if (isRecord(value)
      && value.type === 'response'
      && typeof value.requestId === 'string'
      && value.protocolVersion !== PROTOCOL_VERSION) {
      const pending = this.pending.get(value.requestId)
      if (!pending) return
      clearTimeout(pending.timer)
      this.pending.delete(value.requestId)
      pending.reject(new BridgeClientError({
        code: 'UNSUPPORTED_PROTOCOL_VERSION',
        message: 'The native bridge responded with an unsupported protocol version.',
      }))
      return
    }

    const response = parseResponse(value)
    if (response) {
      const pending = this.pending.get(response.requestId)
      if (!pending) return
      clearTimeout(pending.timer)
      this.pending.delete(response.requestId)
      if (response.success) {
        pending.resolve(response.payload)
      } else {
        pending.reject(new BridgeClientError(response.error))
      }
      return
    }

    const event = parseEvent(value)
    if (!event || !this.sessionId || event.payload.sessionId !== this.sessionId) return
    const listeners = this.eventListeners.get(event.event as BridgeEvent)
    if (!listeners) return
    for (const listener of listeners) {
      listener(event.payload as never)
    }
  }

  private setState(state: ConnectionState): void {
    if (this.state === state) return
    this.state = state
    for (const listener of this.stateListeners) listener(state)
  }
}

export const bridgeClient = new BridgeClient()
