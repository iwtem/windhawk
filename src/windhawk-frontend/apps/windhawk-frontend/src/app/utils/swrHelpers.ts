/**
 * A response that arrived but reports a failure status. `fetch` resolves for any
 * status the server answers with and rejects only on a network error, so without
 * this the caller would be handed a 404's error page as the document it asked
 * for, and its own error branch would never run.
 */
export class HttpError extends Error {
  readonly status: number;

  constructor(status: number, statusText?: string) {
    super(`Request failed with status ${status}${statusText ? ` ${statusText}` : ''}`);
    this.name = 'HttpError';
    this.status = status;
  }
}

// Preserve the callers' signatures without constructing a network request.
export async function fetchText(_input: RequestInfo | URL, _init?: RequestInit): Promise<string> {
  throw new HttpError(503, 'Offline calendar build');
}

export async function fetchJson<T = unknown>(_input: RequestInfo | URL, _init?: RequestInit): Promise<T> {
  throw new HttpError(503, 'Offline calendar build');
}

export async function fetchCatalogJson<T = unknown>(_language: string): Promise<T> {
  throw new HttpError(503, 'Offline calendar build');
}
