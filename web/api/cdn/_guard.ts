import type { VercelRequest, VercelResponse } from '@vercel/node';

const CDN_HOST = 'cdn.projectbyte.cc';

function isPermittedHost(host: string): boolean {
  const bare = host.split(':')[0].toLowerCase();
  if (bare === CDN_HOST) return true;
  if (process.env.VERCEL_ENV !== 'production') {
    if (bare === 'localhost' || bare === '127.0.0.1') return true;
    if (bare.endsWith('.vercel.app')) return true;
  }
  return false;
}

export function enforceCdnHost(req: VercelRequest, res: VercelResponse): boolean {
  const host = typeof req.headers.host === 'string' ? req.headers.host : '';
  if (isPermittedHost(host)) return true;
  res.status(404).end();
  return false;
}

export function applyBaseHeaders(res: VercelResponse): void {
  res.setHeader('X-Robots-Tag', 'noindex, nofollow');
  res.setHeader('X-Content-Type-Options', 'nosniff');
  res.setHeader('Referrer-Policy', 'no-referrer');
  res.setHeader('Cache-Control', 'private, no-store');
}

export function clientIp(req: VercelRequest): string {
  const fwd = typeof req.headers['x-forwarded-for'] === 'string' ? req.headers['x-forwarded-for'] : '';
  const first = fwd.split(',')[0]?.trim();
  if (first) return first;
  return req.socket?.remoteAddress ?? 'unknown';
}
