
FROM ps2dev/ps2dev:latest

ENV PATH=/usr/local/ps2dev/bin:/usr/local/ps2dev/ee/bin:/usr/local/ps2dev/iop/bin:/usr/local/ps2dev/dvp/bin:/usr/local/ps2dev/ps2sdk/bin:/usr/local/bin:/usr/bin:/bin:$PATH

RUN apk add --no-cache make build-base

WORKDIR /src
CMD ["make"]

