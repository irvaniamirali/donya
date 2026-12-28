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

export interface LibraryRoot {
  id: number
  path: string
  displayName: string
  enabled: boolean
  createdAt: string
  lastSuccessfulScan: string | null
  scanGeneration: number
  scanState: string
  lastScanError: string
  monitoringDegraded: boolean
}

export interface LibraryTrack {
  id: number
  path: string
  title: string
  artists: string[]
  album: string
  genres: string[]
  durationMs: number
  fileSize: number
  fileModifiedMs: number
}

export interface LibraryScanProgress {
  rootId: number
  rootPath: string
  state: string
  discoveredFiles: number
  processedFiles: number
  addedTracks: number
  updatedTracks: number
  unchangedTracks: number
  removedTracks: number
  skippedFiles: number
  errors: number
  currentPath: string
  startedAt: string
  totalKnown: boolean
}

export interface LibraryStatistics {
  trackCount: number
  artistCount: number
  albumCount: number
  rootCount: number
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
  'library.databaseStatus': {
    ready: boolean
    code: string
    message: string
    sessionId: string
  }
  'library.roots': {
    requestId: string
    roots: LibraryRoot[]
    sessionId: string
  }
  'library.rootAdded': {
    requestId: string
    rootId: number
    path: string
    created: boolean
    sessionId: string
  }
  'library.rootRemoved': {
    requestId: string
    rootId: number
    removedTracks: number
    sessionId: string
  }
  'library.scanProgress': {
    progress: LibraryScanProgress
    sessionId: string
  }
  'library.scanCompleted': {
    requestId: string
    progress: LibraryScanProgress
    reconciled: boolean
    sessionId: string
  }
  'library.scanBatchCompleted': {
    requestId: string
    cancelled: boolean
    sessionId: string
  }
  'library.searchResults': {
    requestId: string
    query: string
    tracks: LibraryTrack[]
    totalCount: number
    offset: number
    limit: number
    fts5: boolean
    sessionId: string
  }
  'library.statistics': LibraryStatistics & {
    requestId: string
    sessionId: string
  }
  'library.scanCancellationRequested': {
    requestId: string
    rootId: number
    sessionId: string
  }
  'library.operationCancelled': {
    requestId: string
    sessionId: string
  }
  'library.error': {
    requestId: string
    code: string
    message: string
    sessionId: string
  }
}

export interface RequestPayloads {
  'system.ping': Record<string, never>
  'system.getInfo': Record<string, never>
  'system.getCapabilities': Record<string, never>
  'system.frontendReady': { sessionId: string }
  'library.addRoot': Record<string, never>
  'library.listRoots': Record<string, never>
  'library.removeRoot': { rootId: number }
  'library.scan': { rootId?: number }
  'library.cancelScan': { rootId?: number }
  'library.search': {
    text: string
    offset?: number
    limit?: number
    sortField?: 'title' | 'artist' | 'album' | 'path'
    sortOrder?: 'asc' | 'desc'
  }
  'library.getStatistics': Record<string, never>
}

export interface ResponsePayloads {
  'system.ping': { pong: true; timestamp: string }
  'system.getInfo': SystemInfo
  'system.getCapabilities': SystemCapabilities
  'system.frontendReady': { ready: true; sessionId: string }
  'library.addRoot': { accepted: true; alreadyQueued: false }
  'library.listRoots': { accepted: true; alreadyQueued: false }
  'library.removeRoot': { accepted: true; alreadyQueued: false }
  'library.scan': { accepted: true; alreadyQueued: boolean }
  'library.cancelScan': { accepted: true; alreadyQueued: false }
  'library.search': { accepted: true; alreadyQueued: false }
  'library.getStatistics': { accepted: true; alreadyQueued: false }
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
