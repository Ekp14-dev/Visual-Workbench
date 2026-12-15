import { defineConfig } from 'vite';

export default defineConfig({
  optimizeDeps: {
    // FFmpeg creates its own module worker; pre-bundling this package can make Vite point at a missing worker.js.
    exclude: ['@ffmpeg/ffmpeg'],
  },
  server: {
    host: '0.0.0.0',
    port: 4173,
    strictPort: true,
    allowedHosts: true,
  },
  preview: {
    host: '0.0.0.0',
    port: 4173,
    strictPort: true,
    allowedHosts: true,
  },
});
