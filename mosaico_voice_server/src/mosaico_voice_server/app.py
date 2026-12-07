from contextlib import asynccontextmanager
import hmac
import logging

from fastapi import FastAPI, WebSocket
from fastapi.responses import JSONResponse

from .providers import LiveProviders, OfflineProviders, LocalDemoProviders
from .session import Session
from .discovery import HomeAdvertisement, is_home_ipv4
from .history_store import HistoryStore
from .dashboard import install_dashboard


def create_app(settings, providers=None, *, advertiser=None):
    advertisement = (advertiser or HomeAdvertisement(settings.host, settings.port)) if settings.home_lan else None
    @asynccontextmanager
    async def lifespan(app):
        app.state.ready = False
        app.state.store = HistoryStore(settings.history_path, settings.context_threshold)
        app.state.store.recover()
        app.state.providers = providers
        try:
            if app.state.providers is None:
                if settings.mode == "offline":
                    app.state.providers = OfflineProviders(settings.offline_delay)
                elif settings.mode == "local-demo":
                    app.state.providers = LocalDemoProviders(settings)
                else:
                    app.state.providers = LiveProviders(settings)
            await app.state.providers.preflight()
            runner = getattr(app.state.providers, 'runner', None)
            if runner is not None:
                runner.usage_sink = app.state.store.usage
            if advertisement:
                await advertisement.start()
            app.state.ready = True
        except Exception:
            logging.getLogger(__name__).error("Provider preflight failed; /healthz is unavailable")
        try:
            yield
        finally:
            try:
                if advertisement:
                    await advertisement.close()
            finally:
                if app.state.providers:
                    await app.state.providers.close()
                app.state.store.close()

    app = FastAPI(lifespan=lifespan, docs_url=None, redoc_url=None, openapi_url=None)
    app.state.connected = False
    app.state.session = None
    install_dashboard(app, settings)

    @app.get("/healthz")
    async def health():
        ready = app.state.ready
        return JSONResponse({"ready": ready, "mode": settings.mode}, status_code=200 if ready else 503)

    @app.websocket("/v1/device")
    async def device(ws: WebSocket):
        auth = ws.headers.get("authorization", "")
        authorized = (ws.client is not None and is_home_ipv4(ws.client.host)) if settings.home_lan else hmac.compare_digest(auth.encode(), ("Bearer " + settings.token).encode())
        if not authorized:
            await ws.close(code=1008)
            return
        if not app.state.ready or app.state.connected:
            await ws.close(code=1013)
            return
        app.state.connected = True
        try:
            await ws.accept()
            app.state.session = Session(ws, settings, app.state.providers, app.state.store)
            await app.state.session.run()
        finally:
            app.state.session = None
            app.state.connected = False

    return app
