import { useEffect, useRef, useState } from 'react'

import { bridgeClient, BridgeClientError } from '@/bridge/client'
import type {
  ConnectionState,
  LibraryRoot,
  LibraryScanProgress,
  LibraryStatistics,
  LibraryTrack,
  SystemInfo,
} from '@/bridge/types'
import { GlassButton } from '@/components/liquid-glass'

function readableError(error: unknown): string {
  if (error instanceof BridgeClientError) return `${error.code}: ${error.message}`
  if (error instanceof Error) return error.message
  return 'An unexpected bridge error occurred.'
}

function formatDuration(durationMs: number): string {
  if (durationMs < 0) return '—'
  const totalSeconds = Math.floor(durationMs / 1000)
  return `${Math.floor(totalSeconds / 60)}:${String(totalSeconds % 60).padStart(2, '0')}`
}

function formatBytes(bytes: number): string {
  if (bytes < 1024) return `${bytes} B`
  const units = ['KB', 'MB', 'GB', 'TB']
  let value = bytes / 1024
  let unitIndex = 0
  while (value >= 1024 && unitIndex < units.length - 1) {
    value /= 1024
    unitIndex += 1
  }
  return `${value.toFixed(1)} ${units[unitIndex]}`
}

export function App() {
  const [connection, setConnection] = useState<ConnectionState>('disconnected')
  const [databaseReady, setDatabaseReady] = useState(false)
  const [info, setInfo] = useState<SystemInfo>()
  const [roots, setRoots] = useState<LibraryRoot[]>([])
  const [tracks, setTracks] = useState<LibraryTrack[]>([])
  const [statistics, setStatistics] = useState<LibraryStatistics>()
  const [progress, setProgress] = useState<LibraryScanProgress>()
  const [searchText, setSearchText] = useState('')
  const [libraryError, setLibraryError] = useState<string>()
  const [pendingAction, setPendingAction] = useState(false)
  const [nativePingText, setNativePingText] = useState('')
  const [nativeEventText, setNativeEventText] = useState('')
  const latestSearch = useRef(searchText)

  useEffect(() => {
    const removeStateListener = bridgeClient.onStateChange(setConnection)
    const removeStatusListener = bridgeClient.onEvent('library.databaseStatus', (payload) => {
      setDatabaseReady(payload.ready)
      if (!payload.ready) setLibraryError(`${payload.code}: ${payload.message}`)
      if (payload.ready) {
        void bridgeClient.request('library.listRoots', {}).catch((error: unknown) => {
          setLibraryError(readableError(error))
        })
        void bridgeClient.request('library.getStatistics', {}).catch((error: unknown) => {
          setLibraryError(readableError(error))
        })
      }
    })
    const removeBridgeStatusListener = bridgeClient.onEvent('system.notification', (payload) => {
      setNativeEventText(`Native event (1): ${payload.message}`)
    })
    const removeRootsListener = bridgeClient.onEvent('library.roots', (payload) => {
      setDatabaseReady(true)
      setRoots(payload.roots)
    })
    const removeAddedListener = bridgeClient.onEvent('library.rootAdded', () => {
      setPendingAction(false)
      setLibraryError(undefined)
      void bridgeClient.request('library.listRoots', {})
      void bridgeClient.request('library.getStatistics', {})
    })
    const removeRemovedListener = bridgeClient.onEvent('library.rootRemoved', () => {
      setPendingAction(false)
      void bridgeClient.request('library.listRoots', {})
      void bridgeClient.request('library.getStatistics', {})
      void bridgeClient.request('library.search', { text: '' })
    })
    const removeProgressListener = bridgeClient.onEvent('library.scanProgress', (payload) => {
      setProgress(payload.progress)
    })
    const removeCompletedListener = bridgeClient.onEvent('library.scanCompleted', (payload) => {
      setPendingAction(false)
      setProgress(payload.progress)
      setLibraryError(payload.reconciled
        ? undefined
        : 'The scan was incomplete. Existing library entries were preserved.')
      void bridgeClient.request('library.listRoots', {})
      void bridgeClient.request('library.getStatistics', {})
      void bridgeClient.request('library.search', { text: latestSearch.current })
    })
    const removeSearchListener = bridgeClient.onEvent('library.searchResults', (payload) => {
      if (payload.query === latestSearch.current) setTracks(payload.tracks)
    })
    const removeStatisticsListener = bridgeClient.onEvent('library.statistics', (payload) => {
      setStatistics({
        trackCount: payload.trackCount,
        artistCount: payload.artistCount,
        albumCount: payload.albumCount,
        rootCount: payload.rootCount,
      })
    })
    const removeErrorListener = bridgeClient.onEvent('library.error', (payload) => {
      setLibraryError(`${payload.code}: ${payload.message}`)
      setPendingAction(false)
      if (payload.code === 'DATABASE_NOT_READY') setDatabaseReady(false)
    })
    const removeCancelListener = bridgeClient.onEvent('library.operationCancelled', () => {
      setPendingAction(false)
    })

    void bridgeClient.connect()
      .then(async () => {
        const systemInfo = await bridgeClient.request('system.getInfo', {})
        setInfo(systemInfo)
        const ping = await bridgeClient.request('system.ping', {})
        setNativePingText(`Native service responded at ${ping.timestamp}`)
        await Promise.all([
          bridgeClient.request('library.listRoots', {}),
          bridgeClient.request('library.getStatistics', {}),
        ])
      })
      .catch((error: unknown) => setLibraryError(readableError(error)))

    return () => {
      removeStateListener()
      removeStatusListener()
      removeBridgeStatusListener()
      removeRootsListener()
      removeAddedListener()
      removeRemovedListener()
      removeProgressListener()
      removeCompletedListener()
      removeSearchListener()
      removeStatisticsListener()
      removeErrorListener()
      removeCancelListener()
    }
  }, [])

  useEffect(() => {
    latestSearch.current = searchText
  }, [searchText])

  useEffect(() => {
    if (connection !== 'connected' || !databaseReady) return
    const timer = window.setTimeout(() => {
      void bridgeClient.request('library.search', { text: searchText })
        .catch((error: unknown) => setLibraryError(readableError(error)))
    }, 200)
    return () => window.clearTimeout(timer)
  }, [connection, databaseReady, searchText])

  async function addDirectory(): Promise<void> {
    setPendingAction(true)
    setLibraryError(undefined)
    try {
      await bridgeClient.request('library.addRoot', {})
    } catch (error) {
      setLibraryError(readableError(error))
      setPendingAction(false)
    }
  }

  async function scanLibrary(): Promise<void> {
    setPendingAction(true)
    setLibraryError(undefined)
    try {
      await bridgeClient.request('library.scan', {})
    } catch (error) {
      setLibraryError(readableError(error))
      setPendingAction(false)
    }
  }

  async function cancelScan(): Promise<void> {
    try {
      await bridgeClient.request('library.cancelScan', {})
    } catch (error) {
      setLibraryError(readableError(error))
    }
  }

  async function removeDirectory(rootId: number): Promise<void> {
    setLibraryError(undefined)
    try {
      await bridgeClient.request('library.removeRoot', { rootId })
    } catch (error) {
      setLibraryError(readableError(error))
    }
  }

  const connected = connection === 'connected'
  const scanning = progress?.state === 'running'

  return (
    <main className="min-h-screen px-5 py-8 text-slate-100 sm:px-8">
      <div className="mx-auto flex w-full max-w-6xl flex-col gap-6">
        <header className="flex flex-wrap items-end justify-between gap-5">
          <div>
            <p className="text-xs font-semibold tracking-[0.3em] text-cyan-200/70">DONYA DESKTOP</p>
            <h1 className="mt-2 text-4xl font-semibold tracking-tight">Music Library</h1>
            <p className="mt-2 text-sm text-slate-300">
              Local folders, metadata and search stay on this device.
            </p>
          </div>
          <span className={`connection-pill ${connected ? 'connection-pill-ready' : ''}`}>
            <span className="connection-dot" />
            {connection}
          </span>
        </header>

        <section className="foundation-panel" aria-label="Library controls">
          <div className="flex flex-wrap items-center justify-between gap-4">
            <div>
              <h2 className="panel-title">Your music folders</h2>
              <p className="mt-1 text-sm text-slate-400">
                {databaseReady ? 'Changes are reconciled in the background.' : 'Connecting to the local library…'}
              </p>
            </div>
            <div className="flex flex-wrap gap-3">
              <GlassButton
                material="tinted"
                disabled={!connected || !databaseReady || pendingAction}
                onClick={addDirectory}
                className="bg-cyan-200 text-slate-950"
              >
                Add music folder
              </GlassButton>
              <GlassButton
                disabled={!connected || !databaseReady || pendingAction || roots.length === 0}
                onClick={scanLibrary}
              >
                Scan library
              </GlassButton>
              {scanning && (
                <GlassButton disabled={!connected} onClick={cancelScan}>
                  Cancel scan
                </GlassButton>
              )}
            </div>
          </div>

          {roots.length === 0 ? (
            <p className="mt-6 rounded-xl border border-white/10 bg-white/5 px-4 py-5 text-sm text-slate-300">
              No music folders have been added yet.
            </p>
          ) : (
            <ul className="mt-5 grid gap-3">
              {roots.map((root) => (
                <li key={root.id}
                  className="flex flex-wrap items-center justify-between gap-3 rounded-xl border border-white/10 bg-white/5 px-4 py-3">
                  <div className="min-w-0">
                    <p className="font-medium">{root.displayName}</p>
                    <p className="mt-1 break-all text-xs text-slate-400">{root.path}</p>
                    <p className="mt-1 text-xs text-cyan-100/70">
                      {root.scanState.replaceAll('_', ' ')}
                      {root.monitoringDegraded ? ' · periodic reconciliation enabled' : ''}
                    </p>
                  </div>
                  <GlassButton
                    size="sm"
                    disabled={!connected || !databaseReady}
                    onClick={() => void removeDirectory(root.id)}
                  >
                    Remove
                  </GlassButton>
                </li>
              ))}
            </ul>
          )}

          {progress && (
            <div className="mt-5 rounded-xl border border-cyan-100/15 bg-cyan-100/5 px-4 py-3"
              aria-live="polite">
              <div className="flex flex-wrap justify-between gap-2 text-sm">
                <span>{progress.state.replaceAll('_', ' ')} · {progress.rootPath}</span>
                <span>{progress.processedFiles} processed</span>
              </div>
              <p className="mt-2 text-xs text-slate-300">
                {progress.addedTracks} added · {progress.updatedTracks} updated · {progress.removedTracks} removed
                {' · '}{progress.errors} warnings
              </p>
            </div>
          )}
          {libraryError && (
            <p className="mt-4 rounded-xl border border-rose-300/30 bg-rose-950/50 px-4 py-3 text-sm text-rose-100"
              role="alert">
              {libraryError}
            </p>
          )}
        </section>

        <section className="grid gap-4 sm:grid-cols-4" aria-label="Library statistics">
          <Statistic label="Tracks" value={statistics?.trackCount} />
          <Statistic label="Artists" value={statistics?.artistCount} />
          <Statistic label="Albums" value={statistics?.albumCount} />
          <Statistic label="Folders" value={statistics?.rootCount} />
        </section>

        <section className="foundation-panel">
          <div className="flex flex-wrap items-center justify-between gap-4">
            <div>
              <h2 className="panel-title">Search your library</h2>
              <p className="mt-1 text-sm text-slate-400">{tracks.length} results on this page</p>
            </div>
            <label className="w-full max-w-md">
              <span className="sr-only">Search tracks, artists, albums and genres</span>
              <input
                className="w-full rounded-full border border-white/15 bg-white/10 px-4 py-2.5 text-sm text-white outline-none placeholder:text-slate-400 focus:border-cyan-200/60 focus:ring-2 focus:ring-cyan-200/20"
                type="search"
                value={searchText}
                onChange={(event) => setSearchText(event.target.value)}
                placeholder="Search tracks, artists, albums…"
              />
            </label>
          </div>

          {tracks.length === 0 ? (
            <p className="mt-5 text-sm text-slate-400">No matching tracks. Add a folder or adjust your search.</p>
          ) : (
            <div className="mt-5 overflow-x-auto">
              <table className="w-full min-w-[620px] text-left text-sm">
                <thead className="text-xs uppercase tracking-wide text-slate-400">
                  <tr>
                    <th className="pb-3 pr-4 font-medium">Track</th>
                    <th className="pb-3 pr-4 font-medium">Album</th>
                    <th className="pb-3 pr-4 font-medium">Duration</th>
                    <th className="pb-3 font-medium">File</th>
                  </tr>
                </thead>
                <tbody>
                  {tracks.map((track) => (
                    <tr key={track.id} className="border-t border-white/10">
                      <td className="py-3 pr-4">
                        <p className="font-medium">{track.title || 'Untitled'}</p>
                        <p className="mt-1 text-xs text-slate-400">
                          {track.artists.join(', ') || 'Unknown artist'}
                        </p>
                      </td>
                      <td className="py-3 pr-4 text-slate-300">{track.album || '—'}</td>
                      <td className="py-3 pr-4 tabular-nums text-slate-300">
                        {formatDuration(track.durationMs)}
                      </td>
                      <td className="py-3 text-slate-400" title={track.path}>{formatBytes(track.fileSize)}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          )}
        </section>

        <footer className="text-xs text-slate-500">
          Native bridge connected to Donya {info?.applicationVersion ?? ''} · Qt {info?.qtVersion ?? '—'}
          {nativePingText && <span className="mt-1 block">{nativePingText}</span>}
          {nativeEventText && <span className="block">{nativeEventText}</span>}
          {nativePingText && <span className="sr-only">system.ping</span>}
        </footer>
      </div>
    </main>
  )
}

function Statistic({ label, value }: { label: string; value?: number }) {
  return (
    <article className="foundation-panel !p-4">
      <p className="text-xs text-slate-400">{label}</p>
      <p className="mt-1 text-2xl font-semibold tabular-nums">{value ?? '—'}</p>
    </article>
  )
}
