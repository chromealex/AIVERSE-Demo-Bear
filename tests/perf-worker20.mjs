import {parentPort,workerData} from 'node:worker_threads'
globalThis.WorkerGlobalScope=Object;globalThis.self=globalThis;self.postMessage=(...args)=>parentPort.postMessage(...args)
await import(workerData);parentPort.on('message',data=>self.onmessage({data}))
