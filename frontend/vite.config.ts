import tailwindcss from '@tailwindcss/vite'
import react from '@vitejs/plugin-react'
import { fileURLToPath } from 'node:url'
import { defineConfig, type Plugin } from 'vite'

export default defineConfig(({ command }) => {
  const devWebChannelScript: Plugin = {
    name: 'donya-dev-webchannel-script',
    transformIndexHtml(html) {
      return command === 'serve'
        ? html.replace(
          '<script id="qt-webchannel" src="qrc:///qtwebchannel/qwebchannel.js"></script>',
          '',
        )
        : html
    },
  }

  return {
    base: './',
    plugins: [react(), tailwindcss(), devWebChannelScript],
    resolve: {
      alias: {
        '@': fileURLToPath(new URL('./src', import.meta.url)),
      },
    },
    server: {
      host: '127.0.0.1',
      port: 5173,
      strictPort: true,
    },
  }
})
