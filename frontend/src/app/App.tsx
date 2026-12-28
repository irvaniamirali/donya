import { useEffect, useMemo, useState } from 'react'

import { bridgeClient, BridgeClientError } from '@/bridge/client'
import type {
  ConnectionState,
  SystemCapabilities,
  SystemInfo,
} from '@/bridge/types'
import { GlassButton } from '@/components/liquid-glass'

function supportsWebGl2(): boolean {
  try {
    const context = document.createElement('canvas').getContext('webgl2')
    if (!context) return false
    context.getExtension('WEBGL_lose_context')?.loseContext()
    return true
  } catch {
    return false
  }
}

function readableError(error: unknown): string {
  if (error instanceof BridgeClientError) return `${error.code}: ${error.message}`
  if (error instanceof Error) return error.message
  return 'An unexpected bridge error occurred.'
}

export function App() {
  const [connection, setConnection] = useState<ConnectionState>('disconnected')
  const [info, setInfo] = useState<SystemInfo>()
  const [capabilities, setCapabilities] = useState<SystemCapabilities>()
  const [notification, setNotification] = useState<string>()
  const [notificationCount, setNotificationCount] = useState(0)
  const [lastStatus, setLastStatus] = useState<string>('Waiting for native status…')
  const [pingResult, setPingResult] = useState<string>()
  const [error, setError] = useState<string>()
  const [pinging, setPinging] = useState(false)
  const hasWebGl2 = useMemo(() => supportsWebGl2(), [])

  useEffect(() => {
    const removeStateListener = bridgeClient.onStateChange(setConnection)
    const removeStatusListener = bridgeClient.onEvent('system.statusChanged', (payload) => {
      setLastStatus(payload.status)
    })
    const removeNotificationListener = bridgeClient.onEvent('system.notification', (payload) => {
      setNotification(payload.message)
      setNotificationCount((count) => count + 1)
    })
    let active = true

    void bridgeClient.connect()
      .then(async () => {
        const [systemInfo, systemCapabilities, ping] = await Promise.all([
          bridgeClient.request('system.getInfo', {}),
          bridgeClient.request('system.getCapabilities', {}),
          bridgeClient.request('system.ping', {}),
        ])
        if (!active) return
        setInfo(systemInfo)
        setCapabilities(systemCapabilities)
        setPingResult(`Native service responded at ${ping.timestamp}.`)
        setError(undefined)
      })
      .catch((cause: unknown) => {
        if (active) setError(readableError(cause))
      })

    return () => {
      active = false
      removeStateListener()
      removeStatusListener()
      removeNotificationListener()
    }
  }, [])

  async function pingNative(): Promise<void> {
    setPinging(true)
    setError(undefined)
    try {
      const result = await bridgeClient.request('system.ping', {})
      setPingResult(`Native service responded at ${result.timestamp}.`)
    } catch (cause) {
      setError(readableError(cause))
    } finally {
      setPinging(false)
    }
  }

  const connected = connection === 'connected'

  return (
    <main className="min-h-screen px-6 py-10 text-slate-100 sm:px-10">
      <div className="mx-auto flex w-full max-w-4xl flex-col gap-8">
        <header className="flex items-center justify-between gap-6">
          <div>
            <p className="text-xs font-semibold tracking-[0.3em] text-cyan-200/70">DONYA DESKTOP</p>
            <h1 className="mt-2 text-4xl font-semibold tracking-tight">Application foundation</h1>
          </div>
          <span className={`connection-pill ${connected ? 'connection-pill-ready' : ''}`}>
            <span className="connection-dot" />
            {connection}
          </span>
        </header>

        <section className="foundation-panel">
          <div className="flex flex-col gap-4 sm:flex-row sm:items-center sm:justify-between">
            <div>
              <p className="text-sm text-slate-300">Native bridge status</p>
              <p className="mt-1 text-xl font-medium" aria-live="polite">{lastStatus}</p>
            </div>
            <GlassButton
              material="tinted"
              disabled={!connected || pinging}
              onClick={pingNative}
              className="bg-cyan-200 text-slate-950"
            >
              {pinging ? 'Contacting native app…' : 'Ping native service'}
            </GlassButton>
          </div>
          {pingResult && <p className="mt-4 text-sm text-emerald-200" aria-live="polite">{pingResult}</p>}
          {notification && (
            <p className="mt-3 rounded-xl border border-cyan-100/15 bg-cyan-100/5 px-4 py-3 text-sm text-cyan-100"
              aria-live="polite">
              Native event ({notificationCount}): {notification}
            </p>
          )}
          {error && (
            <p className="mt-4 rounded-xl border border-rose-300/30 bg-rose-950/50 px-4 py-3 text-sm text-rose-100"
              role="alert">
              {error}
            </p>
          )}
        </section>

        <section className="grid gap-4 sm:grid-cols-2" aria-label="Application diagnostics">
          <article className="foundation-panel">
            <h2 className="panel-title">Native application</h2>
            <dl className="info-list">
              <InfoRow label="Application" value={info?.applicationName ?? '—'} />
              <InfoRow label="Version" value={info?.applicationVersion ?? '—'} />
              <InfoRow label="Build" value={info?.nativeBuildVersion ?? '—'} />
              <InfoRow label="Qt" value={info?.qtVersion ?? '—'} />
              <InfoRow label="Mode" value={info?.developmentMode ? 'Development' : 'Production'} />
            </dl>
          </article>
          <article className="foundation-panel">
            <h2 className="panel-title">Bridge and rendering</h2>
            <dl className="info-list">
              <InfoRow label="Protocol" value={info ? `v${info.protocolVersion}` : '—'} />
              <InfoRow label="Capabilities" value={capabilities?.methods.join(', ') ?? '—'} />
              <InfoRow label="Liquid Glass" value={hasWebGl2 ? 'WebGL2' : 'CSS fallback'} />
              <InfoRow label="Motion" value={window.matchMedia('(prefers-reduced-motion: reduce)').matches
                ? 'Reduced' : 'Standard'} />
            </dl>
          </article>
        </section>

        <footer className="text-xs text-slate-400">
          This is a bridge and rendering test surface. Audio and library features are not part of this milestone.
        </footer>
      </div>
    </main>
  )
}

function InfoRow({ label, value }: { label: string; value: string }) {
  return (
    <div className="info-row">
      <dt>{label}</dt>
      <dd>{value}</dd>
    </div>
  )
}
