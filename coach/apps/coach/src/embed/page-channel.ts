/** PageChannel of the built-in Coach: the page is reached through the game's own main process, no debug port. */
import type { CoachToPage, FeatureMatrix, PageToCoach } from "@vaim-coach/contracts";
import type { PageChannel } from "../app/services.js";
import { envelope, parsePayload, PendingAcks, type Logger } from "../bridge/messages.js";

const PAGE = "game";

export class EmbedChannel implements PageChannel {
  private readonly acks = new PendingAcks();
  private readonly listeners = new Set<(m: PageToCoach) => void>();
  /** The page's features; null while no adapter runs in it. */
  private matrix: FeatureMatrix | null = null;

  /** `deliver` answers whether an adapter took the message. */
  constructor(
    private readonly deliver: (msg: CoachToPage) => Promise<boolean>,
    private readonly log: Logger,
  ) {}

  attached = (): boolean => this.matrix !== null;
  features = (): FeatureMatrix => this.matrix ?? {};

  async post(body: Parameters<PageChannel["post"]>[0]): Promise<number> {
    return this.send(envelope(body));
  }

  async request(body: Parameters<PageChannel["request"]>[0], opts: { timeoutMs?: number } = {}): ReturnType<PageChannel["request"]> {
    if (!this.attached()) throw new Error("openVaim is not attached");
    const msg = envelope(body);
    return this.acks.request(msg, () => this.send(msg), opts.timeoutMs);
  }

  onMessage(cb: (m: PageToCoach) => void): () => void {
    this.listeners.add(cb);
    return () => void this.listeners.delete(cb);
  }

  /** One raw message from the page. */
  receive(json: string): void {
    const m = parsePayload(json, PAGE, this.log);
    if (!m) return;
    if (m.type === "hello") this.matrix ??= {};
    else if (m.type === "features") this.matrix = m.features;
    else if (m.type === "ack") this.acks.settle(m.id, m);
    else if (m.type === "log") this.log[m.level]("page.log", { msg: m.msg });
    for (const cb of this.listeners) cb(m);
  }

  pageGone(): void {
    this.matrix = null;
    this.acks.failAll("openVaim left the page");
  }

  private async send(msg: CoachToPage): Promise<number> {
    return (await this.deliver(msg)) ? 1 : 0;
  }
}
