import { Headers, type HeadersSource } from "./headers";

export type ResponseOptions = {
  status?: number;
  statusText?: string;
  headers?: HeadersSource;
  url?: string;
};

export class Response {
  readonly status: number;
  readonly statusText: string;
  readonly headers: Headers;
  readonly url: string;
  readonly ok: boolean;
  readonly redirected = false;
  readonly type = "basic";
  bodyUsed = false;
  private readonly body: string;

  constructor(body: string | null = null, { status = 200, statusText = "", headers = [], url = "" }: ResponseOptions = {}) {
    this.body = body ?? "";
    this.status = status;
    this.statusText = statusText;
    this.headers = new Headers(headers);
    this.url = url;
    this.ok = status >= 200 && status < 300;
  }

  async text() {
    this.bodyUsed = true;
    return this.body;
  }

  async json() {
    return JSON.parse(await this.text());
  }

  clone() {
    return new Response(this.body, { status: this.status, statusText: this.statusText, headers: this.headers, url: this.url });
  }
}
