/** An expected refusal or failure; its message goes back to Coach in the ack. */
export class AdapterError extends Error {
  constructor(message: string) {
    super(message);
    this.name = "AdapterError";
  }
}
export const adapterError = (msg: string) => new AdapterError(msg);
